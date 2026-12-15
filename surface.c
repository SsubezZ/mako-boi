#include <string.h>
#include <stdlib.h>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include "mako.h"
#include "notification.h"
#include "surface.h"
#include "wayland.h"

void destroy_surface(struct mako_surface *surface) {
	struct mako_state *state = surface->state;

	struct mako_seat *seat;
	wl_list_for_each(seat, &state->seats, link) {
		if (seat->pointer.paused_surface == surface) {
			resume_surface_notifications(seat, surface);
			seat->pointer.paused_surface = NULL;
		}
	}

	if (state->center_surface == surface) {
		state->center_surface = NULL;
	}
	if (state->center_backdrop == surface) {
		state->center_backdrop = NULL;
	}

	struct mako_notification *notif, *tmp;
	wl_list_for_each_safe(notif, tmp, &state->notifications, link) {
		if (notif->surface == surface) {
			clear_notification_hover(notif);
			notif->surface = NULL;
		}
	}
	wl_list_for_each_safe(notif, tmp, &state->history, link) {
		if (notif->surface == surface) {
			clear_notification_hover(notif);
			notif->surface = NULL;
		}
	}

	wl_list_for_each(seat, &state->seats, link) {
		if (seat->pointer.surface == surface) {
			seat->pointer.surface = NULL;
			seat->pointer.hovered_center_dismiss = false;
		}
		for (size_t i = 0; i < MAX_TOUCHPOINTS; ++i) {
			if (seat->touch.pts[i].surface == surface) {
				seat->touch.pts[i].surface = NULL;
			}
		}
	}

	if (surface->layer_surface != NULL) {
		zwlr_layer_surface_v1_destroy(surface->layer_surface);
	}
	if (surface->surface != NULL) {
		wl_surface_destroy(surface->surface);
	}
	if (surface->frame_callback != NULL) {
		wl_callback_destroy(surface->frame_callback);
	}
	finish_buffer(&surface->buffers[0]);
	finish_buffer(&surface->buffers[1]);

	/* Clean up memory resources */
	free(surface->configured_output);
	wl_list_remove(&surface->link);
	free(surface);
}

void trim_memory(void) {
#if defined(__GLIBC__)
	malloc_trim(0);
#endif
}

static void handle_trim_memory(void *data) {
	struct mako_state *state = data;
	state->trim_timer = NULL;
	trim_memory();
}

// Closing a notification should not block on a malloc_trim() heap walk. Batch
// bursts of closes into a single trim shortly afterwards.
void schedule_trim_memory(struct mako_state *state) {
	if (state->trim_timer != NULL) {
		return;
	}
	state->trim_timer = add_event_loop_timer(&state->event_loop, 500,
		handle_trim_memory, state);
}

struct mako_surface *create_surface(struct mako_state *state, const char *output,
		enum zwlr_layer_shell_v1_layer layer, uint32_t anchor) {
	struct mako_surface *surface = calloc(1, sizeof(*surface));
	if (!surface) {
		return NULL;
	}

	surface->configured_output = strdup(output);
	surface->layer = layer;
	surface->anchor = anchor;
	surface->state = state;

	wl_list_insert(&state->surfaces, &surface->link);
	return surface;
}
