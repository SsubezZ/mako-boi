#ifndef MAKO_CONFIG_H
#define MAKO_CONFIG_H

#include <stdbool.h>
#include <stdint.h>
#include <wayland-client.h>
#include <pango/pango.h>
#include "types.h"

enum mako_binding_action {
	MAKO_BINDING_NONE,
	MAKO_BINDING_DISMISS,
	MAKO_BINDING_DISMISS_NO_HISTORY,
	MAKO_BINDING_DISMISS_GROUP,
	MAKO_BINDING_DISMISS_ALL,
	MAKO_BINDING_INVOKE_ACTION,
	MAKO_BINDING_EXEC,
};

struct mako_binding {
	enum mako_binding_action action;
	char *command;     // for MAKO_BINDING_EXEC
	char *action_name; // for MAKO_BINDING_INVOKE_ACTION
};

enum mako_sort_criteria {
	MAKO_SORT_CRITERIA_TIME = 1,
	MAKO_SORT_CRITERIA_URGENCY = 2,
};

enum mako_icon_location {
	MAKO_ICON_LOCATION_LEFT,
	MAKO_ICON_LOCATION_RIGHT,
	MAKO_ICON_LOCATION_TOP,
	MAKO_ICON_LOCATION_BOTTOM,
};

// Represents which fields in the style were specified in this style. All
// fields in the mako_style structure should have a counterpart here. Inline
// structs are also mirrored.
struct mako_style_spec {
	bool width, height, outer_margin, exclusive_zone, margin, padding, border_size,
		border_radius, font,
		markup, format, text_alignment, actions, default_timeout, ignore_timeout,
		icons, max_icon_size, icon_path, icon_border_radius, group_criteria_spec, invisible, history,
		icon_location, max_visible, layer, output, anchor;
	bool action_buttons, action_button_padding, action_button_spacing,
		action_button_radius, action_button_border_size,
		action_button_text_alignment, action_button_hover_pointer,
		progress_height, progress_radius, progress_spacing;
	struct {
		bool background, text, border, progress, progress_full,
			action_button_background, action_button_text, action_button_border,
			action_button_hover_background, action_button_hover_text,
			action_button_hover_border, action_button_hover_pointer;
	} colors;
	struct {
		bool left, right, middle;
	} button_bindings;
	bool touch_binding, notify_binding;
};


struct mako_style {
	struct mako_style_spec spec;

	int32_t width;
	int32_t height;
	struct mako_directional outer_margin;
	int32_t exclusive_zone;
	struct mako_directional margin;
	struct mako_directional padding;
	struct mako_directional border_radius;
	int32_t border_size;

	bool icons;
	int32_t max_icon_size;
	char *icon_path;
	int32_t icon_border_radius;

	char *font;
	bool markup;
	char *format;
	PangoAlignment text_alignment;

	bool actions;
	int default_timeout; // in ms
	bool ignore_timeout;

	bool action_buttons;
	struct mako_directional action_button_padding;
	int32_t action_button_spacing;
	int32_t action_button_radius;
	int32_t action_button_border_size;
	PangoAlignment action_button_text_alignment;

	bool action_button_hover_pointer;

	int32_t progress_height;
	int32_t progress_radius;
	int32_t progress_spacing;

	struct {
		uint32_t background;
		uint32_t text;
		uint32_t border;
		struct mako_color progress;
		uint32_t progress_full;
		uint32_t action_button_background;
		uint32_t action_button_text;
		uint32_t action_button_border;
		uint32_t action_button_hover_background;
		uint32_t action_button_hover_text;
		uint32_t action_button_hover_border;
	} colors;

	struct mako_criteria_spec group_criteria_spec;

	bool invisible; // Skipped during render, doesn't count toward max_visible
	bool history;
	enum mako_icon_location icon_location;

	int32_t max_visible;
	char *output;
	enum zwlr_layer_shell_v1_layer layer;
	uint32_t anchor;

	struct {
		struct mako_binding left, right, middle;
	} button_bindings;
	struct mako_binding touch_binding, notify_binding;
};

struct mako_config {
	struct wl_list criteria; // mako_criteria::link

	uint32_t sort_criteria; //enum mako_sort_criteria
	uint32_t sort_asc;
	int32_t max_history;
	bool fullscreen_ignore_exclusive_zone;

	// The notification center is a dedicated layer surface. Its style is
	// configured with the `center-` option prefix.
	struct mako_style center_style;
	bool center; // Open the center at startup
	bool center_fit_height;
	bool center_full_height;
	bool center_auto_width;
	bool center_show_history;
	bool center_close_on_empty;
	char *center_label;
	char *center_dismiss_label;
	struct mako_directional center_label_margin;
	struct mako_directional center_dismiss_button_margin;
	int32_t center_header_spacing;
	int32_t center_item_spacing;
	int32_t center_scroll_step;

	struct mako_style superstyle;
};

#define DEFAULT_ACTION_KEY "default"

void init_default_config(struct mako_config *config);
void finish_config(struct mako_config *config);

void init_default_style(struct mako_style *style);
void init_empty_style(struct mako_style *style);
void finish_style(struct mako_style *style);
bool apply_style(struct mako_style *target, const struct mako_style *style);
bool apply_superset_style(
		struct mako_style *target, struct mako_config *config);

int parse_config_arguments(struct mako_config *config, int argc, char **argv);
int load_config_file(struct mako_config *config, char *config_arg);
int reload_config(struct mako_config *config, int argc, char **argv);
bool apply_global_option(struct mako_config *config, const char *name,
	const char *value);

#endif
