#include <getopt.h>
#include <libgen.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wordexp.h>
#include <unistd.h>

#include "config.h"
#include "criteria.h"
#include "string-util.h"
#include "types.h"

static int32_t max(int32_t a, int32_t b) {
	return (a > b) ? a : b;
}

static bool apply_style_option(struct mako_style *style, const char *name,
	const char *value);

void init_default_config(struct mako_config *config) {
	wl_list_init(&config->criteria);
	struct mako_criteria *new_criteria = create_criteria(config);
	init_default_style(&new_criteria->style);
	new_criteria->raw_string = strdup("(root)");

	// Hide grouped notifications by default, and put the group count in
	// their format...
	new_criteria = create_criteria(config);
	init_empty_style(&new_criteria->style);
	new_criteria->grouped = true;
	new_criteria->spec.grouped = true;
	new_criteria->style.invisible = true;
	new_criteria->style.spec.invisible = true;
	new_criteria->style.format = strdup("(%g) <b>%s</b>\n%b");
	new_criteria->style.spec.format = true;
	new_criteria->raw_string = strdup("(default grouped)");

	// ...but make the first one in the group visible.
	new_criteria = create_criteria(config);
	init_empty_style(&new_criteria->style);
	new_criteria->group_index = 0;
	new_criteria->spec.group_index = true;
	new_criteria->style.invisible = false;
	new_criteria->style.spec.invisible = true;
	new_criteria->raw_string = strdup("(default group-index=0)");

	// Define the default format for the hidden placeholder notification.
	new_criteria = create_criteria(config);
	init_empty_style(&new_criteria->style);
	new_criteria->hidden = true;
	new_criteria->spec.hidden = true;
	new_criteria->style.format = strdup("(%h more)");
	new_criteria->style.spec.format = true;
	new_criteria->raw_string = strdup("(default hidden)");

	// Hide notifications while Do Not Disturb mode is active.
	new_criteria = create_criteria(config);
	init_empty_style(&new_criteria->style);
	new_criteria->mode = strdup("do-not-disturb");
	new_criteria->spec.mode = true;
	new_criteria->style.invisible = true;
	new_criteria->style.spec.invisible = true;
	new_criteria->raw_string = strdup("(default do-not-disturb)");

	init_empty_style(&config->superstyle);

	init_default_style(&config->center_style);
	config->center_style.width = 400;
	config->center_style.height = 600;
	config->center_style.padding.top = 10;
	config->center_style.padding.right = 10;
	config->center_style.padding.bottom = 10;
	config->center_style.padding.left = 10;
	config->center_style.border_radius.top = 8;
	config->center_style.border_radius.right = 8;
	config->center_style.border_radius.bottom = 8;
	config->center_style.border_radius.left = 8;
	config->center_style.colors.background = 0x1E1E2EDD;
	config->center_style.colors.text = 0xFFFFFFFF;
	config->center_style.colors.border = 0x4C7899FF;
	config->center_style.exclusive_zone = 0;
	config->center_style.layer = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;

	config->center = false;
	config->center_fit_height = false;
	config->center_full_height = false;
	config->center_auto_width = false;
	config->center_show_history = true;
	config->center_close_on_empty = false;
	config->center_label = strdup("Notifications");
	config->center_dismiss_label = strdup("Dismiss");
	config->center_label_margin = (struct mako_directional){0};
	config->center_dismiss_button_margin = (struct mako_directional){0};
	config->center_header_spacing = 8;
	config->center_item_spacing = 0;
	config->center_scroll_step = 40;

	config->max_history = 5;
	config->fullscreen_ignore_exclusive_zone = true;
	config->sort_criteria = MAKO_SORT_CRITERIA_TIME;
	config->sort_asc = 0;
}

void finish_config(struct mako_config *config) {
	struct mako_criteria *criteria, *tmp;
	wl_list_for_each_safe(criteria, tmp, &config->criteria, link) {
		destroy_criteria(criteria);
	}

	finish_style(&config->center_style);
	free(config->center_label);
	free(config->center_dismiss_label);
	finish_style(&config->superstyle);
}

void init_default_style(struct mako_style *style) {
	style->width = 300;
	style->height = 100;

	style->outer_margin.top = 0;
	style->outer_margin.right = 0;
	style->outer_margin.bottom = 0;
	style->outer_margin.left = 0;
	style->exclusive_zone = 0;

	style->margin.top = 10;
	style->margin.right = 10;
	style->margin.bottom = 10;
	style->margin.left = 10;

	style->padding.top = 5;
	style->padding.right = 5;
	style->padding.bottom = 5;
	style->padding.left = 5;

	style->border_radius.top = 0;
	style->border_radius.right = 0;
	style->border_radius.bottom = 0;
	style->border_radius.left = 0;

	style->border_size = 2;

#ifdef HAVE_ICONS
	style->icons = true;
#else
	style->icons = false;
#endif
	style->max_icon_size = 64;
	style->icon_path = strdup("");  // hicolor and pixmaps are implicit.
	style->icon_border_radius = 0;

	style->font = strdup("monospace 10");
	style->markup = true;
	style->format = strdup("<b>%s</b>\n%b");
	style->text_alignment = PANGO_ALIGN_LEFT;

	style->actions = true;
	style->default_timeout = 0;
	style->ignore_timeout = false;

	style->action_buttons = true;
	style->action_button_padding.top = 3;
	style->action_button_padding.right = 8;
	style->action_button_padding.bottom = 3;
	style->action_button_padding.left = 8;
	style->action_button_spacing = 5;
	style->action_button_radius = 3;
	style->action_button_border_size = 0;
	style->action_button_text_alignment = PANGO_ALIGN_CENTER;
	style->action_button_hover_pointer = true;

	style->progress_height = 4;
	style->progress_radius = 0;
	style->progress_spacing = 5;

	style->colors.background = 0x285577FF;
	style->colors.text = 0xFFFFFFFF;
	style->colors.border = 0x4C7899FF;
	style->colors.progress.value = 0x5588AAFF;
	style->colors.progress.operator = CAIRO_OPERATOR_OVER;
	style->colors.progress_full = 0x00000080;
	style->colors.action_button_background = 0x4C7899FF;
	style->colors.action_button_text = 0xFFFFFFFF;
	style->colors.action_button_border = 0x4C7899FF;
	style->colors.action_button_hover_background = 0x5D8CAEFF;
	style->colors.action_button_hover_text = 0xFFFFFFFF;
	style->colors.action_button_hover_border = 0x5D8CAEFF;

	style->group_criteria_spec.none = true;
	style->invisible = false;
	style->history = true;
	style->icon_location = MAKO_ICON_LOCATION_LEFT;

	style->output = strdup("");
	style->layer = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
	style->max_visible = -1;

	style->anchor =
		ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;

	style->button_bindings.left.action = MAKO_BINDING_INVOKE_ACTION;
	style->button_bindings.left.action_name = strdup(DEFAULT_ACTION_KEY);
	style->button_bindings.right.action = MAKO_BINDING_DISMISS;
	style->button_bindings.middle.action = MAKO_BINDING_NONE;
	style->touch_binding.action = MAKO_BINDING_DISMISS;

	// Everything in the default config is explicitly specified.
	memset(&style->spec, true, sizeof(struct mako_style_spec));
}

void init_empty_style(struct mako_style *style) {
	memset(style, 0, sizeof(struct mako_style));
}

static void finish_binding(struct mako_binding *binding) {
	free(binding->command);
	free(binding->action_name);
}

void finish_style(struct mako_style *style) {
	finish_binding(&style->button_bindings.left);
	finish_binding(&style->button_bindings.middle);
	finish_binding(&style->button_bindings.right);
	finish_binding(&style->touch_binding);
	finish_binding(&style->notify_binding);
	free(style->icon_path);
	free(style->font);
	free(style->format);
	free(style->output);
}

static bool string_differs(const char *a, const char *b) {
	if (a == NULL || b == NULL) {
		return a != b;
	}
	return strcmp(a, b) != 0;
}

static bool binding_differs(const struct mako_binding *a,
		const struct mako_binding *b) {
	return a->action != b->action ||
		string_differs(a->command, b->command) ||
		string_differs(a->action_name, b->action_name);
}

static void copy_binding(struct mako_binding *dst,
		const struct mako_binding *src) {
	if (!binding_differs(dst, src)) {
		return;
	}

	finish_binding(dst);

	*dst = *src;
	if (src->command != NULL) {
		dst->command = strdup(src->command);
	}
	if (src->action_name != NULL) {
		dst->action_name = strdup(src->action_name);
	}
}

// Update `target` with the values specified in `style`. If a failure occurs,
// `target` will remain unchanged.
bool apply_style(struct mako_style *target, const struct mako_style *style) {
	// Try to duplicate strings up front in case allocation fails and we have
	// to bail without changing `target`. Criteria are re-applied on every
	// redraw, so only duplicate strings that actually change.
	char *new_font = NULL;
	char *new_format = NULL;
	char *new_icon_path = NULL;
	char *new_output = NULL;
	bool update_font = false;
	bool update_format = false;
	bool update_icon_path = false;
	bool update_output = false;

	if (style->spec.font && string_differs(target->font, style->font)) {
		new_font = strdup(style->font);
		if (new_font == NULL) {
			fprintf(stderr, "allocation failed\n");
			return false;
		}
		update_font = true;
	}

	if (style->spec.format && string_differs(target->format, style->format)) {
		new_format = strdup(style->format);
		if (new_format == NULL) {
			free(new_font);
			fprintf(stderr, "allocation failed\n");
			return false;
		}
		update_format = true;
	}

	if (style->spec.icon_path &&
			string_differs(target->icon_path, style->icon_path)) {
		new_icon_path = strdup(style->icon_path);
		if (new_icon_path == NULL) {
			free(new_format);
			free(new_font);
			fprintf(stderr, "allocation failed\n");
			return false;
		}
		update_icon_path = true;
	}

	if (style->spec.output && string_differs(target->output, style->output)) {
		new_output = strdup(style->output);
		if (new_output == NULL) {
			free(new_format);
			free(new_font);
			free(new_icon_path);
			fprintf(stderr, "allocation failed\n");
			return false;
		}
		update_output = true;
	}

	// Now on to actually setting things!

	if (style->spec.width) {
		target->width = style->width;
		target->spec.width = true;
	}

	if (style->spec.height) {
		target->height = style->height;
		target->spec.height = true;
	}

	if (style->spec.outer_margin) {
		target->outer_margin = style->outer_margin;
		target->spec.outer_margin = true;
	}

	if (style->spec.exclusive_zone) {
		target->exclusive_zone = style->exclusive_zone;
		target->spec.exclusive_zone = true;
	}

	if (style->spec.margin) {
		target->margin = style->margin;
		target->spec.margin = true;
	}

	if (style->spec.padding) {
		target->padding = style->padding;
		target->spec.padding = true;
	}

	if (style->spec.border_size) {
		target->border_size = style->border_size;
		target->spec.border_size = true;
	}

	if (style->spec.icons) {
		target->icons = style->icons;
		target->spec.icons = true;
	}

	if (style->spec.max_icon_size) {
		target->max_icon_size = style->max_icon_size;
		target->spec.max_icon_size = true;
	}

	if (style->spec.icon_path) {
		if (update_icon_path) {
			free(target->icon_path);
			target->icon_path = new_icon_path;
		}
		target->spec.icon_path = true;
	}

	if (style->spec.icon_border_radius) {
		target->icon_border_radius = style->icon_border_radius;
		target->spec.icon_border_radius = true;
	}

	if (style->spec.font) {
		if (update_font) {
			free(target->font);
			target->font = new_font;
		}
		target->spec.font = true;
	}

	if (style->spec.markup) {
		target->markup = style->markup;
		target->spec.markup = true;
	}

	if (style->spec.format) {
		if (update_format) {
			free(target->format);
			target->format = new_format;
		}
		target->spec.format = true;
	}

	if (style->spec.text_alignment) {
		target->text_alignment = style->text_alignment;
		target->spec.text_alignment = true;
	}

	if (style->spec.actions) {
		target->actions = style->actions;
		target->spec.actions = true;
	}

	if (style->spec.action_buttons) {
		target->action_buttons = style->action_buttons;
		target->spec.action_buttons = true;
	}

	if (style->spec.action_button_padding) {
		target->action_button_padding = style->action_button_padding;
		target->spec.action_button_padding = true;
	}

	if (style->spec.action_button_spacing) {
		target->action_button_spacing = style->action_button_spacing;
		target->spec.action_button_spacing = true;
	}

	if (style->spec.action_button_radius) {
		target->action_button_radius = style->action_button_radius;
		target->spec.action_button_radius = true;
	}

	if (style->spec.action_button_border_size) {
		target->action_button_border_size = style->action_button_border_size;
		target->spec.action_button_border_size = true;
	}

	if (style->spec.action_button_text_alignment) {
		target->action_button_text_alignment =
			style->action_button_text_alignment;
		target->spec.action_button_text_alignment = true;
	}

	if (style->spec.action_button_hover_pointer) {
		target->action_button_hover_pointer =
			style->action_button_hover_pointer;
		target->spec.action_button_hover_pointer = true;
	}

	if (style->spec.progress_height) {
		target->progress_height = style->progress_height;
		target->spec.progress_height = true;
	}

	if (style->spec.progress_radius) {
		target->progress_radius = style->progress_radius;
		target->spec.progress_radius = true;
	}

	if (style->spec.progress_spacing) {
		target->progress_spacing = style->progress_spacing;
		target->spec.progress_spacing = true;
	}

	if (style->spec.colors.action_button_background) {
		target->colors.action_button_background =
			style->colors.action_button_background;
		target->spec.colors.action_button_background = true;
	}

	if (style->spec.colors.action_button_text) {
		target->colors.action_button_text = style->colors.action_button_text;
		target->spec.colors.action_button_text = true;
	}

	if (style->spec.colors.action_button_border) {
		target->colors.action_button_border = style->colors.action_button_border;
		target->spec.colors.action_button_border = true;
	}

	if (style->spec.colors.action_button_hover_background) {
		target->colors.action_button_hover_background =
			style->colors.action_button_hover_background;
		target->spec.colors.action_button_hover_background = true;
	}

	if (style->spec.colors.action_button_hover_text) {
		target->colors.action_button_hover_text =
			style->colors.action_button_hover_text;
		target->spec.colors.action_button_hover_text = true;
	}

	if (style->spec.colors.action_button_hover_border) {
		target->colors.action_button_hover_border =
			style->colors.action_button_hover_border;
		target->spec.colors.action_button_hover_border = true;
	}

	if (style->spec.default_timeout) {
		target->default_timeout = style->default_timeout;
		target->spec.default_timeout = true;
	}

	if (style->spec.ignore_timeout) {
		target->ignore_timeout = style->ignore_timeout;
		target->spec.ignore_timeout = true;
	}

	if (style->spec.colors.background) {
		target->colors.background = style->colors.background;
		target->spec.colors.background = true;
	}

	if (style->spec.colors.text) {
		target->colors.text = style->colors.text;
		target->spec.colors.text = true;
	}

	if (style->spec.colors.border) {
		target->colors.border = style->colors.border;
		target->spec.colors.border = true;
	}

	if (style->spec.colors.progress) {
		target->colors.progress = style->colors.progress;
		target->spec.colors.progress = true;
	}

	if (style->spec.colors.progress_full) {
		target->colors.progress_full = style->colors.progress_full;
		target->spec.colors.progress_full = true;
	}

	if (style->spec.group_criteria_spec) {
		target->group_criteria_spec = style->group_criteria_spec;
		target->spec.group_criteria_spec = true;
	}

	if (style->spec.invisible) {
		target->invisible = style->invisible;
		target->spec.invisible = true;
	}

	if (style->spec.history) {
		target->history = style->history;
		target->spec.history = true;
	}

	if (style->spec.icon_location) {
		target->icon_location = style->icon_location;
		target->spec.icon_location = true;
	}

	if (style->spec.border_radius) {
		target->border_radius = style->border_radius;
		target->spec.border_radius = true;
	}

	if (style->spec.output) {
		if (update_output) {
			free(target->output);
			target->output = new_output;
		}
		target->spec.output = true;
	}

	if (style->spec.anchor) {
		target->anchor = style->anchor;
		target->spec.anchor = true;
	}

	if (style->spec.layer) {
		target->layer = style->layer;
		target->spec.layer = true;
	}

	if (style->spec.max_visible) {
		target->max_visible = style->max_visible;
		target->spec.max_visible = true;
	}

	if (style->spec.button_bindings.left) {
		copy_binding(&target->button_bindings.left, &style->button_bindings.left);
		target->spec.button_bindings.left = true;
	}
	if (style->spec.button_bindings.middle) {
		copy_binding(&target->button_bindings.middle, &style->button_bindings.middle);
		target->spec.button_bindings.middle = true;
	}
	if (style->spec.button_bindings.right) {
		copy_binding(&target->button_bindings.right, &style->button_bindings.right);
		target->spec.button_bindings.right = true;
	}

	if (style->spec.touch_binding) {
		copy_binding(&target->touch_binding, &style->touch_binding);
		target->spec.touch_binding = true;
	}

	if (style->spec.notify_binding) {
		copy_binding(&target->notify_binding, &style->notify_binding);
		target->spec.notify_binding = true;
	}

	return true;
}

// Given a config and a style in which to store the information, this will
// calculate a style that has the maximum value of all the configured criteria
// styles (including the default as a base), for values where it makes sense to
// have a maximum. Those that don't make sense will be unchanged. Usually, you
// want to pass an empty style as the target.
bool apply_superset_style(
		struct mako_style *target, struct mako_config *config) {
	// Specify eveything that we'll be combining.
	target->spec.width = true;
	target->spec.height = true;
	target->spec.outer_margin = true;
	target->spec.exclusive_zone = true;
	target->spec.margin = true;
	target->spec.padding = true;
	target->spec.border_size = true;
	target->spec.border_radius = true;
	target->spec.icons = true;
	target->spec.max_icon_size = true;
	target->spec.default_timeout = true;
	target->spec.markup = true;
	target->spec.actions = true;
	target->spec.action_buttons = true;
	target->spec.action_button_padding = true;
	target->spec.action_button_spacing = true;
	target->spec.action_button_radius = true;
	target->spec.action_button_border_size = true;
	target->spec.action_button_text_alignment = true;
	target->spec.action_button_hover_pointer = true;
	target->spec.progress_height = true;
	target->spec.progress_radius = true;
	target->spec.progress_spacing = true;
	target->spec.history = true;
	target->spec.format = true;

	// The exclusive zone applies to the whole layer surface, so use the
	// global value directly. Combining it like the per-notification values
	// would swallow explicit 0 and -1 values.
	target->exclusive_zone = global_criteria(config)->style.exclusive_zone;

	free(target->format);

	// The "format" needs enough space for one of each specifier.
	target->format = calloc(1, (2 * strlen(VALID_FORMAT_SPECIFIERS)) + 1);
	char *target_format_pos = target->format;

	// Now we loop over the criteria and add together those fields.
	// We can't use apply_style, because it simply overwrites each field.
	struct mako_criteria *criteria;
	wl_list_for_each(criteria, &config->criteria, link) {
		struct mako_style *style = &criteria->style;

		// We can cheat and skip checking whether any of these are specified,
		// since we're looking for the max and unspecified ones will be
		// initialized to zero.
		target->width = max(style->width, target->width);
		target->height = max(style->height, target->height);
		target->outer_margin.top = max(style->outer_margin.top, target->outer_margin.top);
		target->outer_margin.right = max(style->outer_margin.right, target->outer_margin.right);
		target->outer_margin.bottom =
			max(style->outer_margin.bottom, target->outer_margin.bottom);
		target->outer_margin.left = max(style->outer_margin.left, target->outer_margin.left);
		target->margin.top = max(style->margin.top, target->margin.top);
		target->margin.right = max(style->margin.right, target->margin.right);
		target->margin.bottom =
			max(style->margin.bottom, target->margin.bottom);
		target->margin.left = max(style->margin.left, target->margin.left);
		target->padding.top = max(style->padding.top, target->padding.top);
		target->padding.right = max(style->padding.right, target->padding.right);
		target->padding.bottom =
			max(style->padding.bottom, target->padding.bottom);
		target->padding.left = max(style->padding.left, target->padding.left);
		target->border_radius.top = max(style->border_radius.top, target->border_radius.top);
		target->border_radius.right = max(style->border_radius.right, target->border_radius.right);
		target->border_radius.bottom =
			max(style->border_radius.bottom, target->border_radius.bottom);
		target->border_radius.left = max(style->border_radius.left, target->border_radius.left);
		target->border_size = max(style->border_size, target->border_size);
		target->icons = style->icons || target->icons;
		target->max_icon_size = max(style->max_icon_size, target->max_icon_size);
		target->default_timeout =
			max(style->default_timeout, target->default_timeout);

		target->markup |= style->markup;
		target->actions |= style->actions;
		target->action_buttons |= style->action_buttons;
		target->action_button_padding.top =
			max(style->action_button_padding.top, target->action_button_padding.top);
		target->action_button_padding.right =
			max(style->action_button_padding.right, target->action_button_padding.right);
		target->action_button_padding.bottom =
			max(style->action_button_padding.bottom, target->action_button_padding.bottom);
		target->action_button_padding.left =
			max(style->action_button_padding.left, target->action_button_padding.left);
		target->action_button_spacing =
			max(style->action_button_spacing, target->action_button_spacing);
		target->action_button_radius =
			max(style->action_button_radius, target->action_button_radius);
		target->action_button_border_size =
			max(style->action_button_border_size, target->action_button_border_size);
		target->action_button_hover_pointer |=
			style->action_button_hover_pointer;
		target->progress_height =
			max(style->progress_height, target->progress_height);
		target->progress_radius =
			max(style->progress_radius, target->progress_radius);
		target->progress_spacing =
			max(style->progress_spacing, target->progress_spacing);
		target->history |= style->history;

		// We do need to be safe about this one though.
		if (style->spec.format) {
			char *format_pos = style->format;
			char current_specifier[3] = {0};
			while (*format_pos) {
				format_pos = strstr(format_pos, "%");
				if (!format_pos) {
					break;
				}

				// We only want to add the format specifier to the target if we
				// haven't already seen it.
				// Need to copy the specifier into its own string to use strstr
				// here, because there's no way to limit how much of the string
				// it uses in the comparison.
				memcpy(&current_specifier, format_pos, 2);
				if (!strstr(target->format, current_specifier)) {
					memcpy(target_format_pos, format_pos, 2);
					target_format_pos += 2; // This needs to go to the next slot.
				}

				++format_pos; // Enough to move to the next match.
			}
		}
	}

	return true;
}

static char *expand_config_path(const char *path) {
	if (strncmp(path, "/", 1) == 0) {
		return strdup(path);
	}

	if (strncmp(path, "~/", 2) != 0) {
		fprintf(stderr, "Config path must start with / or ~/\n");
		return NULL;
	}

	const char *home = getenv("HOME");
	if (home == NULL) {
		fprintf(stderr, "HOME env var not set\n");
		return NULL;
	}

	return mako_asprintf("%s/%s", home, path + 2);
}

static bool has_prefix(const char *str, const char *prefix) {
	return strncmp(str, prefix, strlen(prefix)) == 0;
}

static bool apply_config_option(struct mako_config *config, const char *name,
		const char *value) {
	if (strcmp(name, "fullscreen-ignore-exclusive-zone") == 0) {
		return parse_boolean(value,
			&config->fullscreen_ignore_exclusive_zone);
	} else if (strcmp(name, "center") == 0) {
		return parse_boolean(value, &config->center);
	} else if (strcmp(name, "center-fit-height") == 0) {
		return parse_boolean(value, &config->center_fit_height);
	} else if (strcmp(name, "center-full-height") == 0) {
		return parse_boolean(value, &config->center_full_height);
	} else if (strcmp(name, "center-auto-width") == 0) {
		return parse_boolean(value, &config->center_auto_width);
	} else if (strcmp(name, "center-show-history") == 0) {
		return parse_boolean(value, &config->center_show_history);
	} else if (strcmp(name, "center-close-on-empty") == 0) {
		return parse_boolean(value, &config->center_close_on_empty);
	} else if (strcmp(name, "center-label") == 0) {
		free(config->center_label);
		return !!(config->center_label = strdup(value));
	} else if (strcmp(name, "center-dismiss-label") == 0) {
		free(config->center_dismiss_label);
		return !!(config->center_dismiss_label = strdup(value));
	} else if (strcmp(name, "center-label-margin") == 0) {
		return parse_directional(value, &config->center_label_margin);
	} else if (strcmp(name, "center-dismiss-button-margin") == 0) {
		return parse_directional(value,
			&config->center_dismiss_button_margin);
	} else if (strcmp(name, "center-header-spacing") == 0) {
		return parse_int_ge(value, &config->center_header_spacing, 0);
	} else if (strcmp(name, "center-item-spacing") == 0) {
		return parse_int_ge(value, &config->center_item_spacing, 0);
	} else if (strcmp(name, "center-scroll-step") == 0) {
		return parse_int_ge(value, &config->center_scroll_step, 1);
	} else if (has_prefix(name, "center-")) {
		const char *rest = name + strlen("center-");
		if (has_prefix(rest, "dismiss-button-")) {
			char *mapped = mako_asprintf("action-button-%s",
				rest + strlen("dismiss-button-"));
			bool ok = apply_style_option(&config->center_style, mapped,
				value);
			free(mapped);
			return ok;
		}
		if (strcmp(rest, "padding") == 0) {
			// Center padding is independent of the border radius. Parse both
			// directly so apply_style_option() cannot clamp one to the other.
			return config->center_style.spec.padding =
				parse_directional(value, &config->center_style.padding);
		}
		if (strcmp(rest, "border-radius") == 0) {
			return config->center_style.spec.border_radius =
				parse_directional(value,
					&config->center_style.border_radius);
		}
		return apply_style_option(&config->center_style, rest, value);
	} else if (strcmp(name, "sort") == 0) {
		if (strcmp(value, "+priority") == 0) {
			config->sort_criteria |= MAKO_SORT_CRITERIA_URGENCY;
			config->sort_asc |= MAKO_SORT_CRITERIA_URGENCY;
		} else if (strcmp(value, "-priority") == 0) {
			config->sort_criteria |= MAKO_SORT_CRITERIA_URGENCY;
			config->sort_asc &= ~MAKO_SORT_CRITERIA_URGENCY;
		} else if (strcmp(value, "+time") == 0) {
			config->sort_criteria |= MAKO_SORT_CRITERIA_TIME;
			config->sort_asc |= MAKO_SORT_CRITERIA_TIME;
		} else if (strcmp(value, "-time") == 0) {
			config->sort_criteria |= MAKO_SORT_CRITERIA_TIME;
			config->sort_asc &= ~MAKO_SORT_CRITERIA_TIME;
		} else {
			return false;
		}
		return true;
	} else if (strcmp(name, "max-history") == 0) {
		return parse_int(value, &config->max_history);
	} else if (strcmp(name, "include") == 0) {
		char *path = expand_config_path(value);
		return path && load_config_file(config, path) == 0;
	}

	return false;
}

static bool apply_style_option(struct mako_style *style, const char *name,
		const char *value) {
	struct mako_style_spec *spec = &style->spec;

	if (strcmp(name, "font") == 0) {
		free(style->font);
		return spec->font = !!(style->font = strdup(value));
	} else if (strcmp(name, "background-color") == 0) {
		return spec->colors.background =
			parse_color(value, &style->colors.background);
	} else if (strcmp(name, "text-color") == 0) {
		return spec->colors.text = parse_color(value, &style->colors.text);
	} else if (strcmp(name, "width") == 0) {
		return spec->width = parse_int_ge(value, &style->width, 1);
	} else if (strcmp(name, "height") == 0) {
		return spec->height = parse_int_ge(value, &style->height, 1);
	} else if (strcmp(name, "outer-margin") == 0) {
		return spec->outer_margin = parse_directional(value, &style->outer_margin);
	} else if (strcmp(name, "exclusive-zone") == 0) {
		return spec->exclusive_zone =
			parse_int_ge(value, &style->exclusive_zone, -1);
	} else if (strcmp(name, "margin") == 0) {
		return spec->margin = parse_directional(value, &style->margin);
	} else if (strcmp(name, "padding") == 0) {
		spec->padding = parse_directional(value, &style->padding);
		if (spec->border_radius && spec->padding) {
			style->padding.left = max(style->border_radius.left, style->padding.left);
			style->padding.right = max(style->border_radius.right, style->padding.right);
		}
		return spec->padding;
	} else if (strcmp(name, "border-size") == 0) {
		return spec->border_size = parse_int_ge(value, &style->border_size, 0);
	} else if (strcmp(name, "border-color") == 0) {
		return spec->colors.border = parse_color(value, &style->colors.border);
	} else if (strcmp(name, "progress-color") == 0) {
		return spec->colors.progress = parse_mako_color(value, &style->colors.progress);
	} else if (strcmp(name, "progress-full-color") == 0) {
		return spec->colors.progress_full =
			parse_color(value, &style->colors.progress_full);
	} else if (strcmp(name, "icons") == 0) {
#ifdef HAVE_ICONS
		return spec->icons =
			parse_boolean(value, &style->icons);
#else
		fprintf(stderr, "Icon support not built in, ignoring icons setting.\n");
		return true;
#endif
	} else if (strcmp(name, "icon-location") == 0) {
		if (!strcmp(value, "left")) {
			style->icon_location = MAKO_ICON_LOCATION_LEFT;
		} else if (!strcmp(value, "right")) {
			style->icon_location = MAKO_ICON_LOCATION_RIGHT;
		} else if (!strcmp(value, "top")) {
			style->icon_location = MAKO_ICON_LOCATION_TOP;
		} else if (!strcmp(value, "bottom")) {
			style->icon_location = MAKO_ICON_LOCATION_BOTTOM;
		} else {
			return false;
		}
		return spec->icon_location = true;
	} else if (strcmp(name, "max-icon-size") == 0) {
		return spec->max_icon_size =
			parse_int_ge(value, &style->max_icon_size, 1);
	} else if (strcmp(name, "icon-path") == 0) {
		free(style->icon_path);
		return spec->icon_path = !!(style->icon_path = strdup(value));
	} else if (strcmp(name, "icon-radius") == 0) {
		spec->icon_border_radius = parse_int_ge(value, &style->icon_border_radius, 0);
		return spec->icon_border_radius;
	} else if (strcmp(name, "markup") == 0) {
		return spec->markup = parse_boolean(value, &style->markup);
	} else if (strcmp(name, "actions") == 0) {
		return spec->actions = parse_boolean(value, &style->actions);
	} else if (strcmp(name, "action-buttons") == 0) {
		return spec->action_buttons = parse_boolean(value, &style->action_buttons);
	} else if (strcmp(name, "action-button-background-color") == 0) {
		return spec->colors.action_button_background =
			parse_color(value, &style->colors.action_button_background);
	} else if (strcmp(name, "action-button-text-color") == 0) {
		return spec->colors.action_button_text =
			parse_color(value, &style->colors.action_button_text);
	} else if (strcmp(name, "action-button-padding") == 0) {
		return spec->action_button_padding =
			parse_directional(value, &style->action_button_padding);
	} else if (strcmp(name, "action-button-spacing") == 0) {
		return spec->action_button_spacing =
			parse_int_ge(value, &style->action_button_spacing, 0);
	} else if (strcmp(name, "action-button-radius") == 0) {
		return spec->action_button_radius =
			parse_int_ge(value, &style->action_button_radius, 0);
	} else if (strcmp(name, "action-button-border-color") == 0) {
		return spec->colors.action_button_border =
			parse_color(value, &style->colors.action_button_border);
	} else if (strcmp(name, "action-button-border-size") == 0) {
		return spec->action_button_border_size =
			parse_int_ge(value, &style->action_button_border_size, 0);
	} else if (strcmp(name, "action-button-text-alignment") == 0) {
		if (strcmp(value, "left") == 0) {
			style->action_button_text_alignment = PANGO_ALIGN_LEFT;
		} else if (strcmp(value, "center") == 0) {
			style->action_button_text_alignment = PANGO_ALIGN_CENTER;
		} else if (strcmp(value, "right") == 0) {
			style->action_button_text_alignment = PANGO_ALIGN_RIGHT;
		} else {
			return false;
		}
		spec->action_button_text_alignment = true;
		return true;
	} else if (strcmp(name, "action-button-hover-background-color") == 0) {
		return spec->colors.action_button_hover_background =
			parse_color(value, &style->colors.action_button_hover_background);
	} else if (strcmp(name, "action-button-hover-text-color") == 0) {
		return spec->colors.action_button_hover_text =
			parse_color(value, &style->colors.action_button_hover_text);
	} else if (strcmp(name, "action-button-hover-border-color") == 0) {
		return spec->colors.action_button_hover_border =
			parse_color(value, &style->colors.action_button_hover_border);
	} else if (strcmp(name, "action-button-hover-pointer") == 0) {
		return spec->action_button_hover_pointer =
			parse_boolean(value, &style->action_button_hover_pointer);
	} else if (strcmp(name, "progress-height") == 0) {
		return spec->progress_height =
			parse_int_ge(value, &style->progress_height, 1);
	} else if (strcmp(name, "progress-radius") == 0) {
		return spec->progress_radius =
			parse_int_ge(value, &style->progress_radius, 0);
	} else if (strcmp(name, "progress-spacing") == 0) {
		return spec->progress_spacing =
			parse_int_ge(value, &style->progress_spacing, 0);
	} else if (strcmp(name, "format") == 0) {
		free(style->format);
		return spec->format = parse_format(value, &style->format);
	} else if (strcmp(name, "text-alignment") == 0) {
		if (strcmp(value, "left") == 0) {
			style->text_alignment = PANGO_ALIGN_LEFT;
		} else if (strcmp(value, "center") == 0) {
			style->text_alignment = PANGO_ALIGN_CENTER;
		} else if (strcmp(value, "right") == 0) {
			style->text_alignment = PANGO_ALIGN_RIGHT;
		} else {
			return false;
		}
		style->spec.text_alignment = true;
		return true;
	} else if (strcmp(name, "default-timeout") == 0) {
		return spec->default_timeout =
			parse_int_ge(value, &style->default_timeout, 0);
	} else if (strcmp(name, "ignore-timeout") == 0) {
		return spec->ignore_timeout =
			parse_boolean(value, &style->ignore_timeout);
	} else if (strcmp(name, "group-by") == 0) {
		return spec->group_criteria_spec =
			parse_criteria_spec(value, &style->group_criteria_spec);
	} else if (strcmp(name, "invisible") == 0) {
		return spec->invisible = parse_boolean(value, &style->invisible);
	} else if (strcmp(name, "history") == 0) {
		return spec->history = parse_boolean(value, &style->history);
	} else if (strcmp(name, "border-radius") == 0) {
		spec->border_radius = parse_directional(value, &style->border_radius);
		if (spec->border_radius && spec->padding) {
			style->padding.left = max(style->border_radius.left, style->padding.left);
			style->padding.right = max(style->border_radius.right, style->padding.right);
		}
		return spec->border_radius;
	} else if (strcmp(name, "max-visible") == 0) {
		return style->spec.max_visible = parse_int(value, &style->max_visible);
	} else if (strcmp(name, "output") == 0) {
		free(style->output);
		style->output = strdup(value);
		style->spec.output = true;
		return true;
	} else if (strcmp(name, "layer") == 0) {
		if (strcmp(value, "background") == 0) {
			style->layer = ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND;
		} else if (strcmp(value, "bottom") == 0) {
			style->layer = ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM;
		} else if (strcmp(value, "top") == 0) {
			style->layer = ZWLR_LAYER_SHELL_V1_LAYER_TOP;
		} else if (strcmp(value, "overlay") == 0) {
			style->layer = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
		} else {
			return false;
		}
		style->spec.layer = true;
		return true;
	} else if (strcmp(name, "anchor") == 0) {
		return spec->anchor = parse_anchor(value, &style->anchor);
	} else if (has_prefix(name, "on-")) {
		struct mako_binding binding = {0};
		if (strcmp(value, "none") == 0) {
			binding.action = MAKO_BINDING_NONE;
		} else if (strcmp(value, "dismiss") == 0) {
			binding.action = MAKO_BINDING_DISMISS;
		} else if (strcmp(value, "dismiss --no-history") == 0) {
			binding.action = MAKO_BINDING_DISMISS_NO_HISTORY;
		} else if (strcmp(value, "dismiss-all") == 0) {
			binding.action = MAKO_BINDING_DISMISS_ALL;
		} else if (strcmp(value, "dismiss-group") == 0) {
			binding.action = MAKO_BINDING_DISMISS_GROUP;
		} else if (strcmp(value, "invoke-default-action") == 0) {
			binding.action = MAKO_BINDING_INVOKE_ACTION;
			binding.action_name = strdup(DEFAULT_ACTION_KEY);
		} else if (has_prefix(value, "invoke-action ")) {
			binding.action = MAKO_BINDING_INVOKE_ACTION;
			binding.action_name = strdup(value + strlen("invoke-action "));
		} else if (has_prefix(value, "exec ")) {
			binding.action = MAKO_BINDING_EXEC;
			binding.command = strdup(value + strlen("exec "));
		} else {
			return false;
		}

		if (strcmp(name, "on-button-left") == 0) {
			copy_binding(&style->button_bindings.left, &binding);
			style->spec.button_bindings.left = true;
		} else if (strcmp(name, "on-button-right") == 0) {
			copy_binding(&style->button_bindings.right, &binding);
			style->spec.button_bindings.right = true;
		} else if (strcmp(name, "on-button-middle") == 0) {
			copy_binding(&style->button_bindings.middle, &binding);
			style->spec.button_bindings.middle = true;
		} else if (strcmp(name, "on-touch") == 0) {
			copy_binding(&style->touch_binding, &binding);
			style->spec.touch_binding = true;
		} else if (strcmp(name, "on-notify") == 0) {
			copy_binding(&style->notify_binding, &binding);
			style->spec.notify_binding = true;
		} else {
			return false;
		}

		return true;
	}

	return false;
}

bool apply_global_option(struct mako_config *config, const char *name,
		const char *value) {
	struct mako_criteria *global = global_criteria(config);
	return apply_style_option(&global->style, name, value) ||
		apply_config_option(config, name, value);
}

static bool file_exists(const char *path) {
	return path && access(path, R_OK) != -1;
}

static char *get_default_config_path() {
	const char *home = getenv("HOME");
	if (home == NULL) {
		fprintf(stderr, "HOME env var not set\n");
		return NULL;
	}

	const char *config_home = getenv("XDG_CONFIG_HOME");
	char *config_home_fallback = NULL;
	if (config_home == NULL || config_home[0] == '\0') {
		config_home_fallback = mako_asprintf("%s/.config", home);
		config_home = config_home_fallback;
	}

	char *config_paths[] = {
		mako_asprintf("%s/.mako/config", home),
		mako_asprintf("%s/mako/config", config_home),
	};

	size_t config_paths_len = sizeof(config_paths) / sizeof(config_paths[0]);
	char *found_path = NULL;
	for (size_t i = 0; i < config_paths_len; ++i) {
		char *path = config_paths[i];
		if (file_exists(path)) {
			found_path = strdup(path);
			break;
		}
	}

	for (size_t i = 0; i < config_paths_len; ++i) {
		free(config_paths[i]);
	}
	free(config_home_fallback);

	return found_path;
}

int load_config_file(struct mako_config *config, char *path) {
	FILE *f = fopen(path, "r");
	if (!f) {
		fprintf(stderr, "Unable to open %s for reading\n", path);
		free(path);
		return -1;
	}
	const char *base = basename(path);

	int ret = 0;
	int lineno = 0;
	char *line = NULL;
	char *section = NULL;

	// Until we hit the first criteria section, we want to be modifying the
	// root criteria's style. We know it's always the first one in the list.
	struct mako_criteria *criteria =
		wl_container_of(config->criteria.next, criteria, link);

	size_t n = 0;
	ssize_t len = 0;
	while ((len = getline(&line, &n, f)) != -1) {
		++lineno;

		// We can't operate on `line` because we need to free it, so
		// make a copy
		char *stripped_line = line;

		// Strip leading whitespace
		while (stripped_line[0] == ' ' || stripped_line[0] == '\t') {
			++stripped_line;
			--len;
		}

		if (stripped_line[0] == '\0' || stripped_line[0] == '\n' ||
				stripped_line[0] == '#') {
			continue;
		}

		if (stripped_line[len - 1] == '\n') {
			stripped_line[--len] = '\0';
		}

		// Strip trailing whitespace
		while (stripped_line[len - 1] == ' ' ||
				stripped_line[len - 1] == '\t') {
			--len;
		}
		stripped_line[len] = '\0';


		if (stripped_line[0] == '[' && stripped_line[len - 1] == ']') {
			// Since we hit the end of the previous criteria section, validate
			// that it doesn't break any rules before moving on.
			if (criteria != NULL && !validate_criteria(criteria)) {
				fprintf(stderr, "Invalid configuration in criteria: [%s]\n",
						criteria->raw_string);
				ret = -1;
				break;
			}

			free(section);
			section = strndup(stripped_line + 1, len - 2);
			criteria = create_criteria(config);
			if (!parse_criteria(section, criteria)) {
				fprintf(stderr, "[%s:%d] Invalid criteria definition\n", base,
						lineno);
				ret = -1;
				break;
			}
			continue;
		}

		char *eq = strchr(stripped_line, '=');
		if (!eq) {
			fprintf(stderr, "[%s:%d] Expected key=value\n", base, lineno);
			ret = -1;
			break;
		}

		bool valid_option = false;
		eq[0] = '\0';

		valid_option = apply_style_option(&criteria->style,
				stripped_line, eq + 1);

		if (!valid_option && section == NULL) {
			valid_option = apply_config_option(config,
					stripped_line, eq + 1);
		}

		if (!valid_option) {
			eq[0] = '=';
			fprintf(stderr, "[%s:%d] Failed to parse option '%s'\n",
				base, lineno, stripped_line);
			ret = -1;
			break;
		}
	}

	// Validate the final criteria section since there was no opening bracket
	// after it to do this in the loop.
	if (ret != -1 && criteria != NULL && !validate_criteria(criteria)) {
		fprintf(stderr, "Invalid configuration in criteria: [%s]\n",
				criteria->raw_string);
		ret = -1;
	}

	free(section);
	free(line);
	fclose(f);
	free(path);
	return ret;
}

int parse_config_arguments(struct mako_config *config, int argc, char **argv) {
	static const struct option long_options[] = {
		{"help", no_argument, 0, 'h'},
		{"config", required_argument, 0, 'c'},
		{"center", required_argument, 0, 0},
		{"center-fit-height", required_argument, 0, 0},
		{"center-full-height", required_argument, 0, 0},
		{"center-auto-width", required_argument, 0, 0},
		{"center-show-history", required_argument, 0, 0},
		{"center-close-on-empty", required_argument, 0, 0},
		{"center-label", required_argument, 0, 0},
		{"center-dismiss-label", required_argument, 0, 0},
		{"fullscreen-ignore-exclusive-zone", required_argument, 0, 0},
		{"center-label-margin", required_argument, 0, 0},
		{"center-dismiss-button-margin", required_argument, 0, 0},
		{"center-header-spacing", required_argument, 0, 0},
		{"center-item-spacing", required_argument, 0, 0},
		{"center-scroll-step", required_argument, 0, 0},
		{"center-font", required_argument, 0, 0},
		{"center-background-color", required_argument, 0, 0},
		{"center-text-color", required_argument, 0, 0},
		{"center-border-color", required_argument, 0, 0},
		{"center-border-size", required_argument, 0, 0},
		{"center-border-radius", required_argument, 0, 0},
		{"center-width", required_argument, 0, 0},
		{"center-height", required_argument, 0, 0},
		{"center-outer-margin", required_argument, 0, 0},
		{"center-exclusive-zone", required_argument, 0, 0},
		{"center-margin", required_argument, 0, 0},
		{"center-padding", required_argument, 0, 0},
		{"center-icons", required_argument, 0, 0},
		{"center-icon-location", required_argument, 0, 0},
		{"center-icon-path", required_argument, 0, 0},
		{"center-max-icon-size", required_argument, 0, 0},
		{"center-icon-radius", required_argument, 0, 0},
		{"center-markup", required_argument, 0, 0},
		{"center-actions", required_argument, 0, 0},
		{"center-action-buttons", required_argument, 0, 0},
		{"center-action-button-background-color", required_argument, 0, 0},
		{"center-dismiss-button-background-color", required_argument, 0, 0},
		{"center-action-button-text-color", required_argument, 0, 0},
		{"center-dismiss-button-text-color", required_argument, 0, 0},
		{"center-action-button-border-color", required_argument, 0, 0},
		{"center-dismiss-button-border-color", required_argument, 0, 0},
		{"center-action-button-border-size", required_argument, 0, 0},
		{"center-dismiss-button-border-size", required_argument, 0, 0},
		{"center-action-button-padding", required_argument, 0, 0},
		{"center-dismiss-button-padding", required_argument, 0, 0},
		{"center-action-button-spacing", required_argument, 0, 0},
		{"center-dismiss-button-spacing", required_argument, 0, 0},
		{"center-action-button-radius", required_argument, 0, 0},
		{"center-dismiss-button-radius", required_argument, 0, 0},
		{"center-action-button-text-alignment", required_argument, 0, 0},
		{"center-dismiss-button-text-alignment", required_argument, 0, 0},
		{"center-action-button-hover-background-color", required_argument, 0, 0},
		{"center-dismiss-button-hover-background-color", required_argument, 0, 0},
		{"center-action-button-hover-text-color", required_argument, 0, 0},
		{"center-dismiss-button-hover-text-color", required_argument, 0, 0},
		{"center-action-button-hover-border-color", required_argument, 0, 0},
		{"center-dismiss-button-hover-border-color", required_argument, 0, 0},
		{"center-action-button-hover-pointer", required_argument, 0, 0},
		{"center-dismiss-button-hover-pointer", required_argument, 0, 0},
		{"center-format", required_argument, 0, 0},
		{"center-text-alignment", required_argument, 0, 0},
		{"center-default-timeout", required_argument, 0, 0},
		{"center-ignore-timeout", required_argument, 0, 0},
		{"center-group-by", required_argument, 0, 0},
		{"center-invisible", required_argument, 0, 0},
		{"center-history", required_argument, 0, 0},
		{"center-max-visible", required_argument, 0, 0},
		{"center-output", required_argument, 0, 0},
		{"center-layer", required_argument, 0, 0},
		{"center-anchor", required_argument, 0, 0},
		{"font", required_argument, 0, 0},
		{"background-color", required_argument, 0, 0},
		{"text-color", required_argument, 0, 0},
		{"width", required_argument, 0, 0},
		{"height", required_argument, 0, 0},
		{"outer-margin", required_argument, 0, 0},
		{"exclusive-zone", required_argument, 0, 0},
		{"margin", required_argument, 0, 0},
		{"padding", required_argument, 0, 0},
		{"border-size", required_argument, 0, 0},
		{"border-color", required_argument, 0, 0},
		{"border-radius", required_argument, 0, 0},
		{"progress-color", required_argument, 0, 0},
		{"progress-full-color", required_argument, 0, 0},
		{"icons", required_argument, 0, 0},
		{"icon-location", required_argument, 0, 0},
		{"icon-path", required_argument, 0, 0},
		{"max-icon-size", required_argument, 0, 0},
		{"icon-radius", required_argument, 0, 0},
		{"markup", required_argument, 0, 0},
		{"actions", required_argument, 0, 0},
		{"action-buttons", required_argument, 0, 0},
		{"action-button-background-color", required_argument, 0, 0},
		{"action-button-text-color", required_argument, 0, 0},
		{"action-button-padding", required_argument, 0, 0},
		{"action-button-spacing", required_argument, 0, 0},
		{"action-button-radius", required_argument, 0, 0},
		{"action-button-border-color", required_argument, 0, 0},
		{"action-button-border-size", required_argument, 0, 0},
		{"action-button-text-alignment", required_argument, 0, 0},
		{"action-button-hover-background-color", required_argument, 0, 0},
		{"action-button-hover-text-color", required_argument, 0, 0},
		{"action-button-hover-border-color", required_argument, 0, 0},
		{"action-button-hover-pointer", required_argument, 0, 0},
		{"progress-height", required_argument, 0, 0},
		{"progress-radius", required_argument, 0, 0},
		{"progress-spacing", required_argument, 0, 0},
		{"format", required_argument, 0, 0},
		{"max-visible", required_argument, 0, 0},
		{"max-history", required_argument, 0, 0},
		{"history", required_argument, 0, 0},
		{"default-timeout", required_argument, 0, 0},
		{"ignore-timeout", required_argument, 0, 0},
		{"output", required_argument, 0, 0},
		{"layer", required_argument, 0, 0},
		{"anchor", required_argument, 0, 0},
		{"sort", required_argument, 0, 0},
		{"group-by", required_argument, 0, 0},
		{"on-button-left", required_argument, 0, 0},
		{"on-button-right", required_argument, 0, 0},
		{"on-button-middle", required_argument, 0, 0},
		{"on-touch", required_argument, 0, 0},
		{0},
	};

	optind = 1;
	char *config_arg = NULL;
	int opt_status = 0;
	while (1) {
		int option_index = -1;
		int c = getopt_long(argc, argv, "hc:", long_options, &option_index);
		if (c < 0) {
			break;
		} else if (c == 'h') {
			opt_status = 1;
			break;
		} else if (c == 'c') {
			free(config_arg);
			config_arg = strdup(optarg);
		} else if (c != 0) {
			opt_status = -1;
			break;
		}
	}

	if (opt_status != 0) {
		free(config_arg);
		return opt_status;
	}

	char *config_path = config_arg ? config_arg : get_default_config_path();
	if (config_path) {
		int config_status = load_config_file(config, config_path);
		if (config_status < 0) {
			return -1;
		}
	}

	optind = 1;
	while (1) {
		int option_index = -1;
		int c = getopt_long(argc, argv, "hc:", long_options, &option_index);
		if (c < 0) {
			break;
		} else if (c == 'h' || c == 'c') {
			continue;
		} else if (c != 0) {
			return -1;
		}

		const char *name = long_options[option_index].name;
		if (!apply_global_option(config, name, optarg)) {
			fprintf(stderr, "Failed to parse option '%s'\n", name);
			return -1;
		}
	}

	return 0;
}

// Returns zero on success, negative on error, positive if we should exit
// immediately due to something the user asked for (like help).
int reload_config(struct mako_config *config, int argc, char **argv) {
	struct mako_config new_config = {0};
	init_default_config(&new_config);

	int args_status = parse_config_arguments(&new_config, argc, argv);

	if (args_status > 0) {
		finish_config(&new_config);
		return args_status;
	} else if (args_status < 0) {
		fprintf(stderr, "Failed to parse config\n");
		finish_config(&new_config);
		return -1;
	}

	apply_superset_style(&new_config.superstyle, &new_config);

	finish_config(config);
	*config = new_config;

	// We have to rebuild the wl_list that contains the criteria, as it is
	// currently pointing to local memory instead of the location of the real
	// criteria struct.
	wl_list_init(&config->criteria);
	wl_list_insert_list(&config->criteria, &new_config.criteria);

	return 0;
}
