#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "center.h"
#include "config.h"
#include "dbus.h"
#include "mako.h"
#include "mode.h"
#include "notification.h"
#include "render.h"
#include "surface.h"
#include "wayland.h"

static const char usage[] =
	"Usage: mako [options...]\n"
	"\n"
	"  -h, --help                          Show help message and quit.\n"
	"  -c, --config <path>                 Path to config file.\n"
	"      --center <0|1>                  Open the notification center at startup.\n"
	"      --center-fit-height <0|1>       Fit the center to the available height,\n"
	"                                      ignoring center-height.\n"
	"      --center-full-height <0|1>      Alias for center-fit-height.\n"
	"      --center-auto-width <0|1>       Size the center from the global\n"
	"                                      notification width.\n"
	"      --center-show-history <0|1>     Show timed-out notifications in the center.\n"
	"      --center-close-on-empty <0|1>   Close the center when its last notification\n"
	"                                      is dismissed.\n"
	"      --center-label <text>           Center header label.\n"
	"      --center-dismiss-label <text>   Center dismiss button label.\n"
	"      --center-label-margin <px>[,<px>...]\n"
	"                                      Margin around the center header label.\n"
	"      --center-dismiss-button-margin <px>[,<px>...]\n"
	"                                      Margin around the dismiss button.\n"
	"      --center-header-spacing <px>   Space below the center header.\n"
	"      --center-item-spacing <px>     Space between center notifications.\n"
	"      --center-scroll-step <px>      Center scroll distance per wheel step.\n"
	"      --center-width <px>             Center width, ignored when\n"
	"                                      center-auto-width is enabled.\n"
	"      --center-height <px>            Center height.\n"
	"      --center-anchor <position>      Center position on output.\n"
	"      --center-layer <layer>          Center layer.\n"
	"      --center-output <name>          Output for the center.\n"
	"      --center-<option>               Any other style option applies to the\n"
	"                                      center when prefixed with `center-`.\n"
	"      --font <font>                   Font family and size.\n"
	"      --background-color <color>      Background color.\n"
	"      --text-color <color>            Text color.\n"
	"      --width <px>                    Notification width.\n"
	"      --height <px>                   Max notification height.\n"
	"      --outer-margin <px>[,<px>...]   Outer margin values, comma separated.\n"
	"                                      Up to four values, with the same\n"
	"                                      meaning as in CSS.\n"
	"      --exclusive-zone <zone>         Layer surface exclusive zone.\n"
	"                                      Use -1 to ignore other exclusive zones.\n"
	"      --fullscreen-ignore-exclusive-zone <0|1>\n"
	"                                     Ignore other exclusive zones while a\n"
	"                                     fullscreen window is focused.\n"
	"      --margin <px>[,<px>...]         Margin values, comma separated.\n"
	"                                      Up to four values, with the same\n"
	"                                      meaning as in CSS.\n"
	"      --padding <px>[,<px>...]        Padding values, comma separated.\n"
	"                                      Up to four values, with the same\n"
	"                                      meaning as in CSS.\n"
	"      --border-size <px>              Border size.\n"
	"      --border-color <color>          Border color.\n"
	"      --border-radius <px>[,<px>...]  Corner radius, comma separated.\n"
	"                                      Up to four values, with the same\n"
	"                                      meaning as in CSS.\n"
	"      --progress-color <color>        Progress indicator color.\n"
	"      --progress-full-color <color>   Full progress track color.\n"
	"      --icons <0|1>                   Show icons in notifications.\n"
	"      --icon-path <path>[:<path>...]  Icon search path, colon delimited.\n"
	"      --max-icon-size <px>            Set max size of icons.\n"
	"      --icon-radius <px>              Icon's corner radius.\n"
	"      --markup <0|1>                  Enable/disable markup.\n"
	"      --actions <0|1>                 Enable/disable application action\n"
	"                                      execution.\n"
	"      --action-buttons <0|1>          Render actions as clickable buttons.\n"
	"      --action-button-background-color <color>\n"
	"                                      Action button background color.\n"
	"      --action-button-text-color <color>\n"
	"                                      Action button text color.\n"
	"      --action-button-padding <px>[,<px>...]\n"
	"                                      Action button padding values.\n"
	"      --action-button-spacing <px>    Space between action buttons.\n"
	"      --action-button-radius <px>     Action button corner radius.\n"
	"      --action-button-border-color <color>\n"
	"                                      Action button border color.\n"
	"      --action-button-border-size <px>\n"
	"                                      Action button border size.\n"
	"      --action-button-text-alignment <left|center|right>\n"
	"                                      Action button label alignment.\n"
	"      --action-button-hover-background-color <color>\n"
	"                                      Action button hover background color.\n"
	"      --action-button-hover-text-color <color>\n"
	"                                      Action button hover text color.\n"
	"      --action-button-hover-border-color <color>\n"
	"                                      Action button hover border color.\n"
	"      --action-button-hover-pointer <0|1>\n"
	"                                      Show pointer on hovered buttons.\n"
	"      --progress-height <px>          Progress bar height.\n"
	"      --progress-radius <px>          Progress bar corner radius.\n"
	"      --progress-spacing <px>         Space around the progress bar.\n"
	"      --format <format>               Format string.\n"
	"      --max-visible <n>               Max visible notifications (-1 for\n"
	"                                      unlimited).\n"
	"      --max-history <n>               Max size of history buffer.\n"
	"      --history <0|1>                 Add expired notifications to history.\n"
	"      --sort <sort_criteria>          Sorts incoming notifications by time\n"
	"                                      and/or priority in ascending(+) or\n"
	"                                      descending(-) order.\n"
	"      --default-timeout <timeout>     Default timeout in milliseconds.\n"
	"      --ignore-timeout <0|1>          Enable/disable notification timeout.\n"
	"      --output <name>                 Show notifications on this output.\n"
	"      --layer <layer>                 Arrange notifications at this layer.\n"
	"      --anchor <position>             Position on output to put notifications.\n"
	"\n"
	"Colors can be specified with the format #RRGGBB or #RRGGBBAA.\n";

static bool init(struct mako_state *state) {
	if (!init_dbus(state)) {
		return false;
	}
	if (!init_wayland(state)) {
		finish_dbus(state);
		return false;
	}
	if (!init_event_loop(&state->event_loop, state->bus, state->display)) {
		finish_dbus(state);
		finish_wayland(state);
		return false;
	}
	wl_list_init(&state->notifications);
	wl_list_init(&state->history);
	wl_array_init(&state->current_modes);
	const char *mode = "default";
	set_modes(state, &mode, 1);
	return true;
}

static void finish(struct mako_state *state) {
	char **mode_ptr;
	wl_array_for_each(mode_ptr, &state->current_modes) {
		free(*mode_ptr);
	}
	wl_array_release(&state->current_modes);

	struct mako_notification *notif, *tmp;
	wl_list_for_each_safe(notif, tmp, &state->notifications, link) {
		destroy_notification(notif);
	}
	wl_list_for_each_safe(notif, tmp, &state->history, link) {
		destroy_notification(notif);
	}

	struct mako_surface *surface, *stmp;
	wl_list_for_each_safe(surface, stmp, &state->surfaces, link) {
		destroy_surface(surface);
	}
	finish_event_loop(&state->event_loop);
	finish_wayland(state);
	finish_dbus(state);
}

int main(int argc, char *argv[]) {
	struct mako_state state = {0};

	state.argc = argc;
	state.argv = argv;

	wl_list_init(&state.surfaces);

	// This is a bit wasteful, but easier than special-casing the reload.
	init_default_config(&state.config);
	int ret = reload_config(&state.config, argc, argv);

	if (ret < 0) {
		finish_config(&state.config);
		return EXIT_FAILURE;
	} else if (ret > 0) {
		finish_config(&state.config);
		printf("%s", usage);
		return EXIT_SUCCESS;
	}

	if (!init(&state)) {
		finish_config(&state.config);
		return EXIT_FAILURE;
	}

	center_set_visible(&state, state.config.center);

	ret = run_event_loop(&state.event_loop);

	finish(&state);
	finish_config(&state.config);

	return ret < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
