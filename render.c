#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <cairo/cairo.h>
#include <pango/pangocairo.h>

#include "center.h"
#include "config.h"
#include "criteria.h"
#include "mako.h"
#include "notification.h"
#include "render.h"
#include "wayland.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "icon.h"

#define M_PI 3.14159265358979323846

// HiDPI conventions: local variables are in surface-local coordinates, unless
// they have a "buffer_" prefix, in which case they are in buffer-local
// coordinates.

static void set_source_u32(cairo_t *cairo, uint32_t color) {
	cairo_set_source_rgba(cairo,
		(color >> (3*8) & 0xFF) / 255.0,
		(color >> (2*8) & 0xFF) / 255.0,
		(color >> (1*8) & 0xFF) / 255.0,
		(color >> (0*8) & 0xFF) / 255.0);
}

static void set_layout_size(PangoLayout *layout, int width, int height,
		int scale) {
	pango_layout_set_width(layout, width * scale * PANGO_SCALE);
	pango_layout_set_height(layout, height * scale * PANGO_SCALE);
}

// Parsing a font description string is relatively expensive and nearly every
// notification shares the same font. Cache the most recently used one and
// return a borrowed reference; Pango copies it into each layout.
static char *cached_font = NULL;
static PangoFontDescription *cached_font_desc = NULL;

static PangoFontDescription *get_font_description(const char *font) {
	if (cached_font != NULL && strcmp(cached_font, font) == 0) {
		return cached_font_desc;
	}

	PangoFontDescription *desc = pango_font_description_from_string(font);
	if (desc == NULL) {
		return NULL;
	}

	char *copy = strdup(font);
	if (copy == NULL) {
		pango_font_description_free(desc);
		return NULL;
	}

	free(cached_font);
	if (cached_font_desc != NULL) {
		pango_font_description_free(cached_font_desc);
	}
	cached_font = copy;
	cached_font_desc = desc;
	return desc;
}

static PangoLayout *create_action_layout(cairo_t *cairo,
		struct mako_style *style, int width, int scale, PangoAlignment alignment,
		const char *text) {
	PangoLayout *layout = pango_cairo_create_layout(cairo);
	pango_layout_set_alignment(layout, alignment);
	pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	pango_layout_set_width(layout, width * scale * PANGO_SCALE);

	PangoFontDescription *desc = get_font_description(style->font);
	if (desc != NULL) {
		pango_layout_set_font_description(layout, desc);
	}

	PangoAttrList *attrs = pango_attr_list_new();
	pango_attr_list_insert(attrs, pango_attr_scale_new(scale));
	pango_layout_set_attributes(layout, attrs);
	pango_attr_list_unref(attrs);

	pango_layout_set_text(layout, text, -1);
	return layout;
}

static void move_to(cairo_t *cairo, double x, double y, int scale) {
	cairo_move_to(cairo, x * scale, y * scale);
}

static void apply_label_markup(PangoLayout *layout, const char *text,
		bool markup, int scale) {
	if (!markup) {
		return;
	}

	PangoAttrList *attrs = NULL;
	char *buf = NULL;
	GError *error = NULL;
	if (pango_parse_markup(text, -1, 0, &attrs, &buf, NULL, &error)) {
		pango_layout_set_text(layout, buf, -1);
		free(buf);
	} else {
		fprintf(stderr, "cannot parse pango markup: %s\n",
			error->message);
		g_error_free(error);
		return;
	}

	if (attrs == NULL) {
		attrs = pango_attr_list_new();
	}
	pango_attr_list_insert(attrs, pango_attr_scale_new(scale));
	pango_layout_set_attributes(layout, attrs);
	pango_attr_list_unref(attrs);
}

static void set_rounded_rectangle(cairo_t *cairo, double x, double y, double width, double height,
		int scale, int radius_top_left, int radius_top_right, int radius_bottom_right, int radius_bottom_left) {
	if (width == 0 || height == 0) {
		return;
	}
	x *= scale;
	y *= scale;
	width *= scale;
	height *= scale;
	radius_top_left *= scale;
	radius_top_right *= scale;
	radius_bottom_right *= scale;
	radius_bottom_left *= scale;
	double degrees = M_PI / 180.0;

	cairo_new_sub_path(cairo);

	cairo_arc(cairo, x + radius_top_left, y + radius_top_left, radius_top_left, 180 * degrees, 270 * degrees);
	cairo_arc(cairo, x + width - radius_top_right, y + radius_top_right, radius_top_right, -90 * degrees, 0 * degrees);
	cairo_arc(cairo, x + width - radius_bottom_right, y + height - radius_bottom_right, radius_bottom_right, 0 * degrees, 90 * degrees);
	cairo_arc(cairo, x + radius_bottom_left, y + height - radius_bottom_left, radius_bottom_left, 90 * degrees, 180 * degrees);

	cairo_close_path(cairo);
}

static cairo_subpixel_order_t get_cairo_subpixel_order(
		enum wl_output_subpixel subpixel) {
	switch (subpixel) {
	case WL_OUTPUT_SUBPIXEL_UNKNOWN:
	case WL_OUTPUT_SUBPIXEL_NONE:
		return CAIRO_SUBPIXEL_ORDER_DEFAULT;
	case WL_OUTPUT_SUBPIXEL_HORIZONTAL_RGB:
		return CAIRO_SUBPIXEL_ORDER_RGB;
	case WL_OUTPUT_SUBPIXEL_HORIZONTAL_BGR:
		return CAIRO_SUBPIXEL_ORDER_BGR;
	case WL_OUTPUT_SUBPIXEL_VERTICAL_RGB:
		return CAIRO_SUBPIXEL_ORDER_VRGB;
	case WL_OUTPUT_SUBPIXEL_VERTICAL_BGR:
		return CAIRO_SUBPIXEL_ORDER_VBGR;
	}
	abort();
}

static void set_font_options(cairo_t *cairo, struct mako_surface *surface) {
	if (surface->surface_output == NULL) {
		return;
	}

	cairo_font_options_t *fo = cairo_font_options_create();
	if (surface->surface_output->subpixel == WL_OUTPUT_SUBPIXEL_NONE ||
	    surface->surface_output->subpixel == WL_OUTPUT_SUBPIXEL_UNKNOWN) {
		cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
	} else {
		cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_SUBPIXEL);
		cairo_font_options_set_subpixel_order(fo,
			get_cairo_subpixel_order(surface->surface_output->subpixel));
	}
	cairo_set_font_options(cairo, fo);
	cairo_font_options_destroy(fo);
}

// Removes leading and trailing lines that contain no visible text. Markup tags
// are ignored when deciding whether a line is empty, and lines that change the
// tag nesting depth are kept so the markup stays balanced.
static bool is_markup_tag(const char *p, const char *line_end) {
	if (*p != '<') {
		return false;
	}
	const char *close = memchr(p, '>', line_end - p);
	if (close == NULL) {
		return false;
	}
	const char *name = p + 1;
	if (name < close && *name == '/') {
		++name;
	}
	// Pango tag names always start with an ASCII letter. Anything else (for
	// example "a < b") is ordinary text, not markup.
	return name < close && isalpha((unsigned char)*name);
}

static void trim_empty_lines(char *text) {
	char *end = text + strlen(text);
	int depth = 0;
	char *first = NULL;
	char *last_end = NULL;

	for (char *line = text; ; ) {
		char *newline = strchr(line, '\n');
		char *line_end = newline != NULL ? newline : end;
		int depth_before = depth;
		bool has_text = false;

		for (char *p = line; p < line_end; ) {
			if (is_markup_tag(p, line_end)) {
				char *close = memchr(p, '>', line_end - p);
				if (close > p + 1 && close[-1] != '/') {
					depth += p[1] == '/' ? -1 : 1;
				}
				p = close + 1;
				continue;
			}
			if (!isspace((unsigned char)*p)) {
				has_text = true;
			}
			p++;
		}

		if (has_text || depth != depth_before) {
			if (first == NULL) {
				first = line;
			}
			last_end = line_end;
		}

		if (newline == NULL) {
			break;
		}
		line = newline + 1;
	}

	if (first == NULL) {
		text[0] = '\0';
		return;
	}

	size_t len = last_end - first;
	memmove(text, first, len);
	text[len] = '\0';
}

static char *format_notification_text(struct mako_style *style,
		struct mako_notification *notif) {
	char *text = format_text_alloc(style->format, format_notif_text, notif);
	if (text != NULL) {
		trim_empty_lines(text);
	}
	return text;
}

static int render_notification(cairo_t *cairo, struct mako_state *state, struct mako_surface *surface,
		struct mako_style *style, const char *text, struct mako_icon *icon, int offset_y, int scale,
		struct mako_hotspot *hotspot, int progress, struct wl_list *actions) {
	int border_size = 2 * style->border_size;
	int padding_height = style->padding.top + style->padding.bottom;
	int padding_width = style->padding.left + style->padding.right;
	int radius_top_left = style->border_radius.top;
	int radius_top_right = style->border_radius.right;
	int radius_bottom_right = style->border_radius.bottom;
	int radius_bottom_left = style->border_radius.left;
	int icon_radius = style->icon_border_radius;
	bool icon_vertical = style->icon_location == MAKO_ICON_LOCATION_TOP ||
		style->icon_location == MAKO_ICON_LOCATION_BOTTOM;

	// If the compositor has forced us to shrink down, do so.
	int notif_width =
		(style->width <= surface->width) ? style->width : surface->width;

	// offset_x is for the entire draw operation inside the surface
	int offset_x;
	if (surface->anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT) {
		offset_x = surface->width - notif_width - style->margin.right;
	} else if (surface->anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT) {
		offset_x = style->margin.left;
	} else { // CENTER has nothing to & with, so it's the else case
		offset_x = (surface->width - notif_width) / 2;
	}

	// text_x is the offset of the text inside our draw operation
	double text_x = style->padding.left;
	if (icon != NULL && style->icon_location == MAKO_ICON_LOCATION_LEFT) {
		text_x = icon->width + 2*style->padding.left;
	}

	// text_y is the offset of the text inside our draw operation
	double text_y = style->padding.top;
	if (icon != NULL && style->icon_location == MAKO_ICON_LOCATION_TOP) {
		text_y = icon->height + 2*style->padding.top;
	}

	// Lay out one button per notification action underneath the text. The
	// buttons share the available width and each stores its own clickable
	// area in the corresponding mako_action.
	int action_count = 0;
	if (style->action_buttons && actions != NULL) {
		struct mako_action *action;
		wl_list_for_each(action, actions, link) {
			if (action->title != NULL && action->title[0] != '\0') {
				++action_count;
			}
		}
	}

	int action_spacing = style->action_button_spacing;
	int action_border = style->action_button_border_size;
	int action_button_width = 0;
	int action_text_width = 0;
	int action_height = 0;
	if (action_count > 0) {
		int inner_width = notif_width - border_size -
			style->padding.left - style->padding.right;
		if (inner_width < action_count) {
			inner_width = action_count;
		}
		if (action_count > 1 &&
				action_spacing > (inner_width - action_count) / (action_count - 1)) {
			action_spacing = (inner_width - action_count) / (action_count - 1);
		}
		if (action_spacing < 0) {
			action_spacing = 0;
		}
		action_button_width =
			(inner_width - action_spacing * (action_count - 1)) / action_count;
		if (action_border > action_button_width / 2) {
			action_border = action_button_width / 2;
		}
		action_text_width = action_button_width -
			style->action_button_padding.left -
			style->action_button_padding.right - 2 * action_border;
		if (action_text_width < 1) {
			action_text_width = 1;
		}

		struct mako_action *action;
		wl_list_for_each(action, actions, link) {
			if (action->title == NULL || action->title[0] == '\0') {
				continue;
			}
			PangoLayout *action_layout = create_action_layout(cairo, style,
					action_text_width, scale,
					style->action_button_text_alignment, action->title);
			int width, height;
			pango_layout_get_pixel_size(action_layout, &width, &height);
			g_object_unref(action_layout);
			if (height / scale > action_height) {
				action_height = height / scale;
			}
		}
		action_height += style->action_button_padding.top +
			style->action_button_padding.bottom + 2 * action_border;
		if (action_height < 1) {
			action_height = 1;
		}
	}
	int action_row_height =
		(action_count > 0) ? action_spacing + action_height : 0;

	// The progress bar occupies its own row between the text and the actions.
	// A progress value of 0 still shows the full-width track, so an empty bar
	// is visible instead of disappearing entirely.
	bool show_progress = progress >= 0;
	int progress_bar_width = 0;
	int progress_bar_full_width = 0;
	int progress_bar_height = style->progress_height;
	int progress_row_height = 0;
	if (show_progress) {
		if (progress_bar_height < 1) {
			progress_bar_height = 1;
		}
		int inner_width = notif_width - border_size -
			style->padding.left - style->padding.right;
		if (inner_width < 0) {
			inner_width = 0;
		}
		progress_bar_full_width = inner_width;
		// The value hint is client-controlled, so clamp before multiplying
		// to avoid overflowing the int arithmetic.
		int clamped_progress = progress;
		if (clamped_progress < 0) {
			clamped_progress = 0;
		} else if (clamped_progress > 100) {
			clamped_progress = 100;
		}
		progress_bar_width =
			(int)((int64_t)inner_width * clamped_progress / 100);
		progress_row_height = style->progress_spacing + progress_bar_height;
	}

	double text_layout_width = notif_width - border_size - padding_width;
	if (icon && ! icon_vertical) {
		text_layout_width -= icon->width;
		text_layout_width -= style->icon_location == MAKO_ICON_LOCATION_LEFT ?
			(style->padding.left * 2) : (style->padding.right * 2);
	}
	double text_layout_height = style->height - border_size - padding_height -
		progress_row_height - action_row_height;
	if (text_layout_height < 1) {
		text_layout_height = 1;
	}
	if (icon && icon_vertical) {
		text_layout_height -= icon->height;
		text_layout_height -= style->icon_location == MAKO_ICON_LOCATION_TOP ?
			(style->padding.top * 2) : (style->padding.bottom * 2);
	}

	set_font_options(cairo, surface);

	PangoLayout *layout = pango_cairo_create_layout(cairo);
	set_layout_size(layout, text_layout_width, text_layout_height, scale);
	pango_layout_set_alignment(layout, style->text_alignment);
	pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	PangoFontDescription *desc = get_font_description(style->font);
	if (desc != NULL) {
		pango_layout_set_font_description(layout, desc);
	}

	PangoAttrList *attrs = NULL;
	GError *error = NULL;
	char *buf = NULL;
	if (pango_parse_markup(text, -1, 0, &attrs, &buf, NULL, &error)) {
		pango_layout_set_text(layout, buf, -1);
		free(buf);
	} else {
		fprintf(stderr, "cannot parse pango markup: %s\n", error->message);
		g_error_free(error);
		// fallback to plain text
		pango_layout_set_text(layout, text, -1);
	}

	if (attrs == NULL) {
		attrs = pango_attr_list_new();
	}
	pango_attr_list_insert(attrs, pango_attr_scale_new(scale));
	pango_layout_set_attributes(layout, attrs);
	pango_attr_list_unref(attrs);

	int buffer_text_height = 0;
	int buffer_text_width = 0;

	// If there's no text to be rendered, the notification can shrink down
	// smaller than the line height.
	if (pango_layout_get_character_count(layout) > 0) {
		pango_layout_get_pixel_size(layout, &buffer_text_width, &buffer_text_height);
	}
	int text_height = buffer_text_height / scale;
	int text_width = buffer_text_width / scale;

	if (text_height > text_layout_height) {
		text_height = text_layout_height;
	}

	int notif_height = text_height + border_size + padding_height +
		progress_row_height + action_row_height;
	if (icon && icon_vertical) {
		notif_height += icon->height;
		notif_height += style->icon_location == MAKO_ICON_LOCATION_TOP ?
			style->padding.top : style->padding.bottom;
	}
	if (icon != NULL && ! icon_vertical && icon->height > text_height) {
		notif_height = icon->height + border_size + padding_height +
			progress_row_height + action_row_height;
	}
	if (notif_height < radius_top_left + radius_bottom_left) {
		notif_height = radius_top_left + radius_bottom_left + border_size;
	}
	if (notif_height < radius_top_right + radius_bottom_right) {
		notif_height = radius_top_right + radius_bottom_right + border_size;
	}

	int content_height = notif_height - border_size - padding_height -
		progress_row_height - action_row_height;

	int notif_background_width = notif_width - style->border_size;

	// Define the shape of the notification. The stroke is drawn centered on
	// the edge of the fill, so we need to inset the shape by half the
	// border_size.
	set_rounded_rectangle(cairo,
		offset_x + style->border_size / 2.0,
		offset_y + style->border_size / 2.0,
		notif_background_width,
		notif_height - style->border_size,
		scale, radius_top_left, radius_top_right, radius_bottom_right, radius_bottom_left);

	// Render background, keeping the path.
	set_source_u32(cairo, style->colors.background);
	cairo_fill_preserve(cairo);

	// Render the border on the path preserved by cairo_fill_preserve(), using
	// the SOURCE operator to clip away the background and progress beneath.
	// This is the only way to make the background appear to line up with the
	// inside of a rounded border, while not revealing any of the background
	// when using a translucent border color.
	cairo_save(cairo);
	set_source_u32(cairo, style->colors.border);
	cairo_set_operator(cairo, CAIRO_OPERATOR_SOURCE);
	cairo_set_line_width(cairo, style->border_size * scale);
	cairo_stroke(cairo);
	cairo_restore(cairo);

	if (icon != NULL) {
		// Render icon
		double xpos = -1;
		double ypos = -1;
		double ypos_center;
		if (action_count > 0) {
			// Center the icon in the text area, above the action buttons.
			ypos_center = offset_y + style->border_size + style->padding.top +
				(content_height - icon->height) / 2;
		} else {
			ypos_center = offset_y + style->border_size +
				(notif_height - icon->height - border_size) / 2;
		}
		double xpos_center = offset_x + style->border_size +
			(notif_width - icon->width - border_size) / 2;

		switch (style->icon_location) {
		case MAKO_ICON_LOCATION_LEFT:
			xpos = offset_x + style->border_size +
				style->padding.left;
			ypos = ypos_center;
			break;
		case MAKO_ICON_LOCATION_RIGHT:
			xpos = offset_x + notif_width - style->border_size -
				style->padding.right - icon->width;
			ypos = ypos_center;
			break;
		case MAKO_ICON_LOCATION_TOP:
			xpos = xpos_center;
			ypos = offset_y + style->border_size +
				style->padding.top;
			break;
		case MAKO_ICON_LOCATION_BOTTOM:
			xpos = xpos_center;
			ypos = offset_y + style->border_size + style->padding.top +
				content_height - icon->height;
			break;
		}
		cairo_save(cairo);
		set_rounded_rectangle(cairo, xpos, ypos, icon->width, icon->height, scale, icon_radius, icon_radius, icon_radius, icon_radius);
		cairo_clip(cairo);
		draw_icon(cairo, icon, xpos, ypos, scale);
		cairo_restore(cairo);
	}

	if (icon_vertical) {
		text_x = (notif_width - text_width - border_size) / 2;
	} else if (action_count == 0 && !show_progress) {
		text_y = (notif_height - text_height - border_size) / 2;
	}

	// Render text
	set_source_u32(cairo, style->colors.text);
	move_to(cairo,
		offset_x + style->border_size + text_x,
		offset_y + style->border_size + text_y,
		scale);
	pango_cairo_update_layout(cairo, layout);
	pango_cairo_show_layout(cairo, layout);

	// Render the progress bar between the text and the action buttons
	if (show_progress) {
		int x = offset_x + style->border_size + style->padding.left;
		int y = offset_y + style->border_size + style->padding.top +
			content_height + style->progress_spacing;
		int radius = style->progress_radius;
		if (radius > progress_bar_height / 2) {
			radius = progress_bar_height / 2;
		}
		if (progress_bar_width > 0 && radius > progress_bar_width / 2) {
			radius = progress_bar_width / 2;
		}

		cairo_save(cairo);

		// Full-width track, so the remaining percentage is visible.
		cairo_set_operator(cairo, CAIRO_OPERATOR_OVER);
		cairo_new_path(cairo);
		set_rounded_rectangle(cairo, x, y, progress_bar_full_width,
				progress_bar_height, scale,
				radius, radius, radius, radius);
		set_source_u32(cairo, style->colors.progress_full);
		cairo_fill(cairo);

		// Filled portion for the current progress value.
		cairo_set_operator(cairo, style->colors.progress.operator);
		cairo_new_path(cairo);
		set_rounded_rectangle(cairo, x, y, progress_bar_width,
				progress_bar_height, scale,
				radius, radius, radius, radius);
		set_source_u32(cairo, style->colors.progress.value);
		cairo_fill(cairo);

		cairo_restore(cairo);
	}

	// Render action buttons below the text
	if (action_count > 0) {
		int x = offset_x + style->border_size + style->padding.left;
		int y = offset_y + style->border_size + style->padding.top +
			content_height + progress_row_height + action_spacing;

		struct mako_action *action;
		wl_list_for_each(action, actions, link) {
			if (action->title == NULL || action->title[0] == '\0') {
				continue;
			}
			int button_border = action_border;
			bool hovered = action->hover;
			uint32_t background = hovered ?
				style->colors.action_button_hover_background :
				style->colors.action_button_background;
			uint32_t border_color = hovered ?
				style->colors.action_button_hover_border :
				style->colors.action_button_border;
			uint32_t text_color = hovered ?
				style->colors.action_button_hover_text :
				style->colors.action_button_text;

			cairo_new_path(cairo);
			set_rounded_rectangle(cairo, x, y, action_button_width,
					action_height, scale,
					style->action_button_radius, style->action_button_radius,
					style->action_button_radius, style->action_button_radius);
			set_source_u32(cairo, background);
			cairo_fill(cairo);

			if (button_border > 0) {
				cairo_new_path(cairo);
				set_rounded_rectangle(cairo,
						x + button_border / 2.0, y + button_border / 2.0,
						action_button_width - button_border,
						action_height - button_border, scale,
						style->action_button_radius, style->action_button_radius,
						style->action_button_radius, style->action_button_radius);
				set_source_u32(cairo, border_color);
				cairo_set_line_width(cairo, button_border * scale);
				cairo_stroke(cairo);
			}

			PangoLayout *action_layout = create_action_layout(cairo, style,
					action_text_width, scale,
					style->action_button_text_alignment, action->title);
			int label_width, label_height;
			pango_layout_get_pixel_size(action_layout, &label_width, &label_height);
			(void)label_width;
			// Pango handles horizontal alignment within the layout, so the
			// layout starts at the left edge of the label area.
			double label_x =
				x + button_border + style->action_button_padding.left;
			double label_y = y + button_border + style->action_button_padding.top +
				(action_height - style->action_button_padding.top -
					style->action_button_padding.bottom - 2 * button_border -
					(double)label_height / scale) / 2;
			set_source_u32(cairo, text_color);
			move_to(cairo, label_x, label_y, scale);
			pango_cairo_update_layout(cairo, action_layout);
			pango_cairo_show_layout(cairo, action_layout);
			g_object_unref(action_layout);

			action->hotspot.x = x;
			action->hotspot.y = y;
			action->hotspot.width = action_button_width;
			action->hotspot.height = action_height;

			x += action_button_width + action_spacing;
		}
	}

	// Update hotspot with calculated location
	if (hotspot != NULL) {
		hotspot->x = offset_x;
		hotspot->y = offset_y;
		hotspot->width = notif_width;
		hotspot->height = notif_height;
	}

	g_object_unref(layout);

	return notif_height;
}

static void clip_rendered_hotspots(struct mako_notification *notif,
		int32_t top, int32_t bottom);
static void clear_rendered_hotspots(struct mako_notification *notif);

static uint64_t hash_bytes(uint64_t h, const void *data, size_t len) {
	const unsigned char *bytes = data;
	for (size_t i = 0; i < len; ++i) {
		h ^= bytes[i];
		h *= 1099511628211ULL;
	}
	return h;
}

static uint64_t hash_u64(uint64_t h, uint64_t value) {
	return hash_bytes(h, &value, sizeof(value));
}

static uint64_t hash_string(uint64_t h, const char *value) {
	if (value == NULL) {
		return hash_u64(h, 0);
	}
	return hash_bytes(h, value, strlen(value) + 1);
}

// Fingerprint every input that can change a row's height. The formatted text
// is included too, so a notification update invalidates the cached height.
static uint64_t notification_row_hash(struct mako_surface *surface,
		struct mako_style *style, const char *text, struct mako_icon *icon,
		int progress, struct wl_list *actions) {
	uint64_t h = 1469598103934665603ULL;
	h = hash_string(h, text);
	h = hash_string(h, style->font);
	h = hash_u64(h, (uint32_t)surface->width);
	h = hash_u64(h, (uint32_t)style->width);
	h = hash_u64(h, (uint32_t)style->height);
	h = hash_u64(h, (uint32_t)style->padding.top);
	h = hash_u64(h, (uint32_t)style->padding.bottom);
	h = hash_u64(h, (uint32_t)style->padding.left);
	h = hash_u64(h, (uint32_t)style->padding.right);
	h = hash_u64(h, (uint32_t)style->border_size);
	h = hash_u64(h, (uint32_t)style->border_radius.top);
	h = hash_u64(h, (uint32_t)style->border_radius.right);
	h = hash_u64(h, (uint32_t)style->border_radius.bottom);
	h = hash_u64(h, (uint32_t)style->border_radius.left);
	h = hash_u64(h, style->icons ? 1 : 0);
	h = hash_u64(h, (uint32_t)style->max_icon_size);
	h = hash_u64(h, (uint32_t)style->icon_location);
	h = hash_u64(h, style->action_buttons ? 1 : 0);
	h = hash_u64(h, (uint32_t)style->action_button_spacing);
	h = hash_u64(h, (uint32_t)style->action_button_padding.top);
	h = hash_u64(h, (uint32_t)style->action_button_padding.bottom);
	h = hash_u64(h, (uint32_t)style->action_button_padding.left);
	h = hash_u64(h, (uint32_t)style->action_button_padding.right);
	h = hash_u64(h, (uint32_t)style->action_button_border_size);
	h = hash_u64(h, (uint32_t)style->progress_height);
	h = hash_u64(h, (uint32_t)style->progress_spacing);
	h = hash_u64(h, (uint32_t)progress);
	if (icon != NULL) {
		h = hash_u64(h, (uint32_t)icon->width);
		h = hash_u64(h, (uint32_t)icon->height);
	} else {
		h = hash_u64(h, UINT64_MAX);
	}

	size_t action_count = 0;
	struct mako_action *action;
	wl_list_for_each(action, actions, link) {
		if (action->title == NULL || action->title[0] == '\0') {
			continue;
		}
		h = hash_string(h, action->key);
		h = hash_string(h, action->title);
		++action_count;
	}
	return hash_u64(h, action_count);
}

void render(struct mako_surface *surface, struct pool_buffer *buffer, int scale,
		int *rendered_width, int *rendered_height) {
	struct mako_state *state = surface->state;
	cairo_t *cairo = buffer->cairo;

	*rendered_width = *rendered_height = 0;

	if (wl_list_empty(&state->notifications)) {
		return;
	}

	// Clear
	cairo_save(cairo);
	cairo_set_source_rgba(cairo, 0, 0, 0, 0);
	cairo_set_operator(cairo, CAIRO_OPERATOR_SOURCE);
	cairo_paint(cairo);
	cairo_restore(cairo);

	// The content may have shrunk since the previous frame, so clamp the
	// scroll offset before laying out to avoid drawing a blank viewport.
	if (surface->configured && surface->height > 0) {
		int max_offset = surface->content_height - surface->height;
		if (max_offset < 0) {
			max_offset = 0;
		}
		if (surface->scroll_offset > max_offset) {
			surface->scroll_offset = max_offset;
		}
	}

	if (surface->configured && surface->height > 0) {
		cairo_save(cairo);
		cairo_rectangle(cairo, 0, 0, surface->width * scale,
			surface->height * scale);
		cairo_clip(cairo);
	}

	int total_height = 0;
	int max_width = 0;
	int pending_bottom_margin = 0;
	size_t visible_count = 0;
	size_t hidden_count = 0;
	size_t total_notifications = 0;
	struct mako_notification *notif;

	// Action hotspots from a previous frame are no longer valid: the
	// notification may have been hidden, resized or restyled since then.
	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->surface != surface) {
			continue;
		}
		struct mako_action *action;
		wl_list_for_each(action, &notif->actions, link) {
			action->hotspot.width = 0;
			action->hotspot.height = 0;
		}
	}

	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->surface != surface) {
			continue;
		}
		++total_notifications;

		// Immediately before rendering we need to re-match all of the criteria
		// so that matches against the anchor and output work even if the
		// output was automatically assigned by the compositor.
		int rematch_count =
			apply_each_criteria(&state->config.criteria, notif, true);
		if (rematch_count == -1) {
			// We encountered an allocation failure or similar while applying
			// criteria. The notification may be partially matched, but the
			// worst case is that it has an empty style, so bail.
			fprintf(stderr, "Failed to apply criteria\n");
			break;
		} else if (rematch_count == 0) {
			// This should be impossible, since the global criteria is always
			// present in a mako_config and matches everything.
			fprintf(stderr, "Notification matched zero criteria?!\n");
			break;
		}

		// Note that by this point, everything in the style is guaranteed to
		// be specified, so we don't need to check.
		struct mako_style *style = &notif->style;

		if (style->max_visible >= 0 &&
				visible_count >= (size_t)style->max_visible) {
			++hidden_count;
			continue;
		}

		if (style->invisible) {
			continue;
		}

		char *text = format_notification_text(style, notif);
		if (text == NULL) {
			fprintf(stderr, "Unable to allocate memory to render notification\n");
			break;
		}

		if (style->margin.top > pending_bottom_margin) {
			total_height += style->margin.top;
		} else {
			total_height += pending_bottom_margin;
		}

		int draw_y = total_height - surface->scroll_offset;
		struct mako_icon *icon = (style->icons) ? notif->icon : NULL;
		uint64_t row_hash = notification_row_hash(surface, style, text,
			icon, notif->progress, &notif->actions);

		bool row_cached = notif->row_height_valid &&
			notif->row_height_scale == scale &&
			notif->row_height_hash == row_hash;
		bool row_offscreen = false;
		if (row_cached) {
			// draw_y is already relative to the scrolled surface, so the
			// viewport is [0, surface height], not [scroll_offset, ...].
			int viewport_bottom =
				(surface->configured && surface->height > 0) ?
				surface->height : INT32_MAX;
			row_offscreen = draw_y + notif->row_height <= 0 ||
				draw_y >= viewport_bottom;
		}

		int notif_height;
		if (row_offscreen) {
			// The row is entirely outside the visible part of the surface, so
			// reuse its cached height instead of laying it out and drawing it.
			notif_height = notif->row_height;
			clear_rendered_hotspots(notif);
		} else {
			notif_height = render_notification(
				cairo, state, surface, style, text, icon, draw_y, scale,
				&notif->hotspot, notif->progress, &notif->actions);
			notif->row_height_valid = true;
			notif->row_height = notif_height;
			notif->row_height_scale = scale;
			notif->row_height_hash = row_hash;
			clip_rendered_hotspots(notif, 0,
				surface->configured ? surface->height : total_height);
		}
		free(text);

		int notif_width =
			style->width + style->margin.left + style->margin.right;

		total_height += notif_height;
		if (max_width < notif_width) {
			max_width = notif_width;
		}
		pending_bottom_margin = style->margin.bottom;

		if (notif->group_index < 1) {
			// If the notification is ungrouped, or is the first in a group, it
			// counts against max_visible. Even if other notifications in the
			// group are rendered based on criteria, a group is considered a
			// single entity for this purpose.
			++visible_count;
		}
	}

	if (hidden_count > 0) {
		struct mako_notification *hidden_notif = create_notification(state);
		if (hidden_notif != NULL) {
			hidden_notif->surface = surface;
			hidden_notif->hidden = true;
			apply_each_criteria(&state->config.criteria, hidden_notif,
				false);

			struct mako_style *style = &hidden_notif->style;
			if (!style->invisible) {
				if (style->margin.top > pending_bottom_margin) {
					total_height += style->margin.top;
				} else {
					total_height += pending_bottom_margin;
				}

				struct mako_hidden_format_data data = {
					.hidden = hidden_count,
					.count = total_notifications,
				};
				char *text = format_text_alloc(style->format,
					format_hidden_text, &data);
				if (text != NULL) {
					trim_empty_lines(text);
					int hidden_height = render_notification(
						cairo, state, surface, style, text, NULL,
						total_height - surface->scroll_offset,
						scale, NULL, -1, NULL);
					free(text);
					total_height += hidden_height;
					pending_bottom_margin = style->margin.bottom;
				}
			}
			destroy_notification(hidden_notif);
		}
	}

	if (surface->configured && surface->height > 0) {
		cairo_restore(cairo);
	}

	surface->content_height = total_height + pending_bottom_margin;
	int max_offset = surface->content_height -
		(surface->configured ? surface->height : 0);
	if (max_offset < 0) {
		max_offset = 0;
	}
	if (surface->scroll_offset > max_offset) {
		surface->scroll_offset = max_offset;
		surface->clamp_redraw = true;
	}
	if (surface->scroll_offset < 0) {
		surface->scroll_offset = 0;
		surface->clamp_redraw = true;
	}

	// The caller decides whether the surface should grow to fit the content
	// or stretch to the usable output height, so report the full content size.
	*rendered_width = max_width;
	*rendered_height = surface->content_height;
}

static void clear_rendered_hotspots(struct mako_notification *notif) {
	notif->hotspot.width = 0;
	notif->hotspot.height = 0;
	struct mako_action *action;
	wl_list_for_each(action, &notif->actions, link) {
		action->hotspot.width = 0;
		action->hotspot.height = 0;
	}
}

// Hotspots are exposed to the input code even when a row is partially hidden
// by the viewport. Clip them to the same area that cairo clips the drawing to.
static void clip_hotspot(struct mako_hotspot *hotspot, int32_t top,
		int32_t bottom) {
	int32_t hotspot_top = hotspot->y;
	int32_t hotspot_bottom = hotspot->y + hotspot->height;
	if (hotspot_top < top) {
		hotspot_top = top;
	}
	if (hotspot_bottom > bottom) {
		hotspot_bottom = bottom;
	}
	if (hotspot_bottom <= hotspot_top) {
		hotspot->width = 0;
		hotspot->height = 0;
		return;
	}
	hotspot->y = hotspot_top;
	hotspot->height = hotspot_bottom - hotspot_top;
}

static void clip_rendered_hotspots(struct mako_notification *notif,
		int32_t top, int32_t bottom) {
	clip_hotspot(&notif->hotspot, top, bottom);
	struct mako_action *action;
	wl_list_for_each(action, &notif->actions, link) {
		clip_hotspot(&action->hotspot, top, bottom);
	}
}

// Draw one notification as a card inside the center. The notification keeps
// its own style, but the center controls spacing and horizontal placement.
// Notification margins are reset so they don't add extra gaps around the card.
static int render_center_row(cairo_t *cairo, struct mako_surface *surface,
		struct mako_notification *notif, int y, int x_offset,
		int inner_width, int scale) {
	struct mako_style style = notif->style;
	style.margin.top = 0;
	style.margin.right = 0;
	style.margin.bottom = 0;
	style.margin.left = 0;
	if (surface->state->config.center_auto_width) {
		// The center uses the normal notification width. Fit per-app
		// notifications to it instead of letting their own width resize the
		// center. Toasts keep the per-app width.
		int normal_width = global_criteria(&surface->state->config)->style.width;
		if (normal_width >= 1) {
			style.width = normal_width;
		}
	}
	if (style.width > inner_width) {
		style.width = inner_width;
	}
	if (style.width < 1) {
		style.width = 1;
	}

	char *text = format_notification_text(&style, notif);
	if (text == NULL) {
		return 0;
	}

	struct mako_icon *icon = (style.icons) ? notif->icon : NULL;

	// Render in the panel's content area. A left-anchored view with
	// inner_width makes render_notification place the card at x=0, and the
	// translation moves it into the padded panel content box.
	struct mako_surface view = *surface;
	view.width = inner_width;
	view.anchor = ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT;

	cairo_save(cairo);
	cairo_translate(cairo, x_offset, 0);
	int height = render_notification(cairo, surface->state, &view, &style,
		text, icon, y, scale, &notif->hotspot, notif->progress,
		&notif->actions);
	cairo_restore(cairo);

	// Keep hit-testing in panel coordinates.
	notif->hotspot.x += x_offset;
	struct mako_action *action;
	wl_list_for_each(action, &notif->actions, link) {
		action->hotspot.x += x_offset;
	}

	free(text);
	return height;
}

void render_center(struct mako_surface *surface, struct pool_buffer *buffer,
		int scale, int *rendered_width, int *rendered_height) {
	struct mako_state *state = surface->state;
	struct mako_config *config = &state->config;
	struct mako_style *style = &config->center_style;
	cairo_t *cairo = buffer->cairo;

	*rendered_width = *rendered_height = 0;

	cairo_save(cairo);
	cairo_set_source_rgba(cairo, 0, 0, 0, 0);
	cairo_set_operator(cairo, CAIRO_OPERATOR_SOURCE);
	cairo_paint(cairo);
	cairo_restore(cairo);

	int border = style->border_size;
	if (border < 0) {
		border = 0;
	}

	struct mako_notification *notif;

	// Auto width always follows the global notification width, not the widest
	// per-app notification. Notifications are fitted to this width when they
	// are rendered as rows below, so the center stays stable.
	int wanted_width = style->width;
	if (config->center_auto_width) {
		int normal_width = global_criteria(config)->style.width;
		if (normal_width >= 1) {
			wanted_width = normal_width + style->padding.left +
				style->padding.right + 2 * border;
		}
	}
	if (wanted_width < 1) {
		wanted_width = 1;
	}
	if (surface->surface_output != NULL &&
			surface->surface_output->width > 0 &&
			wanted_width > surface->surface_output->width) {
		wanted_width = surface->surface_output->width;
	}

	int panel_width = surface->configured ? surface->width : wanted_width;
	int panel_height = surface->configured ? surface->height : style->height;
	if (panel_width < 1) {
		panel_width = wanted_width;
	}
	if (panel_height < 1) {
		panel_height = style->height;
	}

	int x0 = style->padding.left + border;
	int y0 = style->padding.top + border;
	int inner_width = panel_width - x0 - style->padding.right - border;
	if (inner_width < 1) {
		inner_width = 1;
	}
	int row_x = x0 + style->margin.left;
	int row_inner_width =
		inner_width - style->margin.left - style->margin.right;
	if (row_inner_width < 1) {
		row_inner_width = 1;
	}
	int viewport_bottom = panel_height - style->padding.bottom - border;

	set_font_options(cairo, surface);

	// Panel background and border.
	set_rounded_rectangle(cairo, 0, 0, panel_width, panel_height, scale,
		style->border_radius.top, style->border_radius.right,
		style->border_radius.bottom, style->border_radius.left);
	set_source_u32(cairo, style->colors.background);
	cairo_fill_preserve(cairo);
	if (border > 0) {
		cairo_new_path(cairo);
		set_rounded_rectangle(cairo, border / 2.0, border / 2.0,
			panel_width - border, panel_height - border, scale,
			style->border_radius.top, style->border_radius.right,
			style->border_radius.bottom, style->border_radius.left);
		cairo_set_line_width(cairo, border * scale);
		set_source_u32(cairo, style->colors.border);
		cairo_stroke(cairo);
	}

	const char *label = config->center_label ? config->center_label : "";
	const char *dismiss =
		config->center_dismiss_label ? config->center_dismiss_label : "";

	struct mako_style button_style = *style;
	struct mako_style *fallback = &global_criteria(config)->style;
	if (!button_style.spec.colors.action_button_background) {
		button_style.colors.action_button_background =
			fallback->colors.action_button_background;
	}
	if (!button_style.spec.colors.action_button_text) {
		button_style.colors.action_button_text =
			fallback->colors.action_button_text;
	}
	if (!button_style.spec.colors.action_button_border) {
		button_style.colors.action_button_border =
			fallback->colors.action_button_border;
	}
	if (!button_style.spec.colors.action_button_hover_background) {
		button_style.colors.action_button_hover_background =
			fallback->colors.action_button_hover_background;
	}
	if (!button_style.spec.colors.action_button_hover_text) {
		button_style.colors.action_button_hover_text =
			fallback->colors.action_button_hover_text;
	}
	if (!button_style.spec.colors.action_button_hover_border) {
		button_style.colors.action_button_hover_border =
			fallback->colors.action_button_hover_border;
	}
	if (!button_style.spec.action_button_padding) {
		button_style.action_button_padding =
			fallback->action_button_padding;
	}
	if (!button_style.spec.action_button_spacing) {
		button_style.action_button_spacing =
			fallback->action_button_spacing;
	}
	if (!button_style.spec.action_button_radius) {
		button_style.action_button_radius =
			fallback->action_button_radius;
	}
	if (!button_style.spec.action_button_border_size) {
		button_style.action_button_border_size =
			fallback->action_button_border_size;
	}
	if (!button_style.spec.action_button_text_alignment) {
		button_style.action_button_text_alignment =
			fallback->action_button_text_alignment;
	}
	if (!button_style.spec.action_button_hover_pointer) {
		button_style.action_button_hover_pointer =
			fallback->action_button_hover_pointer;
	}

	int action_border = button_style.action_button_border_size;
	if (action_border < 0) {
		action_border = 0;
	}
	PangoLayout *button_layout = create_action_layout(cairo, &button_style,
		inner_width, scale, button_style.action_button_text_alignment, dismiss);
	apply_label_markup(button_layout, dismiss, style->markup, scale);
	int button_text_width, button_text_height;
	pango_layout_get_pixel_size(button_layout, &button_text_width,
		&button_text_height);
	button_text_width /= scale;
	button_text_height /= scale;

	int button_width = button_text_width +
		button_style.action_button_padding.left + button_style.action_button_padding.right +
		2 * action_border;
	int button_height = button_text_height +
		button_style.action_button_padding.top + button_style.action_button_padding.bottom +
		2 * action_border;
	if (button_width < 1) {
		button_width = 1;
	}
	if (button_height < 1) {
		button_height = 1;
	}
	if (button_text_width < 1) {
		button_text_width = 1;
	}
	// The measuring layout was sized to the whole header. Resize it to the
	// button so centered/right-aligned text stays inside the button.
	pango_layout_set_width(button_layout,
		button_text_width * scale * PANGO_SCALE);

	struct mako_directional label_margin = config->center_label_margin;
	struct mako_directional button_margin =
		config->center_dismiss_button_margin;
	int button_box_width = button_width + button_margin.left +
		button_margin.right;
	int button_box_height = button_height + button_margin.top +
		button_margin.bottom;

	int label_width = inner_width - button_box_width -
		style->action_button_spacing - label_margin.left -
		label_margin.right;
	if (label_width < 1) {
		label_width = 1;
	}
	PangoLayout *label_layout = create_action_layout(cairo, style,
		label_width, scale, PANGO_ALIGN_LEFT, label);
	apply_label_markup(label_layout, label, style->markup, scale);
	int label_width_px, label_height_px;
	pango_layout_get_pixel_size(label_layout, &label_width_px, &label_height_px);
	int label_height = label_height_px / scale;

	int label_box_height = label_height + label_margin.top +
		label_margin.bottom;
	int header_content_height = button_box_height > label_box_height ?
		button_box_height : label_box_height;
	if (header_content_height < 0) {
		header_content_height = 0;
	}
	int header_height = header_content_height + config->center_header_spacing;
	int header_x = x0;
	int header_y = y0;

	int button_x = header_x + inner_width - button_margin.right - button_width;
	int button_y = header_y + button_margin.top +
		(header_content_height - button_box_height) / 2;
	int label_x = header_x + label_margin.left;
	int label_y = header_y + label_margin.top +
		(header_content_height - label_box_height) / 2;

	set_source_u32(cairo, style->colors.text);
	move_to(cairo, label_x, label_y, scale);
	pango_cairo_show_layout(cairo, label_layout);
	g_object_unref(label_layout);

	bool dismiss_hover = false;
	struct mako_seat *seat;
	wl_list_for_each(seat, &state->seats, link) {
		if (seat->pointer.surface == surface &&
				seat->pointer.hovered_center_dismiss) {
			dismiss_hover = true;
			break;
		}
	}

	uint32_t button_background = dismiss_hover ?
		button_style.colors.action_button_hover_background :
		button_style.colors.action_button_background;
	uint32_t button_text = dismiss_hover ?
		button_style.colors.action_button_hover_text :
		button_style.colors.action_button_text;
	uint32_t button_border = dismiss_hover ?
		button_style.colors.action_button_hover_border :
		button_style.colors.action_button_border;

	cairo_new_path(cairo);
	set_rounded_rectangle(cairo, button_x, button_y, button_width,
		button_height, scale, button_style.action_button_radius,
		button_style.action_button_radius, button_style.action_button_radius,
		button_style.action_button_radius);
	set_source_u32(cairo, button_background);
	cairo_fill_preserve(cairo);
	if (action_border > 0) {
		// Inset the stroke like the notification action buttons, so a 1px
		// border is fully visible instead of being half-clipped.
		cairo_new_path(cairo);
		set_rounded_rectangle(cairo, button_x + action_border / 2.0,
			button_y + action_border / 2.0,
			button_width - action_border, button_height - action_border,
			scale, button_style.action_button_radius,
			button_style.action_button_radius,
			button_style.action_button_radius,
			button_style.action_button_radius);
		cairo_set_line_width(cairo, action_border * scale);
		set_source_u32(cairo, button_border);
		cairo_stroke(cairo);
	}
	set_source_u32(cairo, button_text);
	move_to(cairo, button_x + action_border + button_style.action_button_padding.left,
		button_y + action_border + button_style.action_button_padding.top, scale);
	pango_cairo_show_layout(cairo, button_layout);
	g_object_unref(button_layout);

	surface->dismiss_hotspot.x = button_x;
	surface->dismiss_hotspot.y = button_y;
	surface->dismiss_hotspot.width = button_width;
	surface->dismiss_hotspot.height = button_height;

	int row_y = header_y + header_height;

	int clip_height = viewport_bottom - row_y;
	if (clip_height < 0) {
		clip_height = 0;
	}
	cairo_save(cairo);
	cairo_rectangle(cairo, row_x * scale, row_y * scale,
		row_inner_width * scale, clip_height * scale);
	cairo_clip(cairo);

	int item_spacing = config->center_item_spacing;
	bool first_row = true;
	wl_list_for_each(notif, &state->notifications, link) {
		if (!center_shows_notification(state, notif)) {
			// Transients are drawn on toast surfaces, not here, so their
			// hotspots must be left alone.
			if (notif->surface == surface) {
				clear_rendered_hotspots(notif);
			}
			continue;
		}
		clear_rendered_hotspots(notif);
		if (!first_row) {
			row_y += item_spacing;
		} else {
			row_y += style->margin.top;
		}
		int draw_y = row_y - surface->scroll_offset;
		int height = render_center_row(cairo, surface, notif, draw_y,
			row_x, row_inner_width, scale);
		clip_rendered_hotspots(notif, row_y, viewport_bottom);
		row_y += height;
		first_row = false;
	}

	if (config->center_show_history) {
		wl_list_for_each(notif, &state->history, link) {
			if (!center_shows_notification(state, notif)) {
				clear_notification_hover(notif);
				if (notif->surface == surface) {
					clear_rendered_hotspots(notif);
				}
				continue;
			}
			clear_rendered_hotspots(notif);
			if (!first_row) {
				row_y += item_spacing;
			} else {
				row_y += style->margin.top;
			}
			int draw_y = row_y - surface->scroll_offset;
			int height = render_center_row(cairo, surface, notif, draw_y,
				row_x, row_inner_width, scale);
			clip_rendered_hotspots(notif, row_y, viewport_bottom);
			row_y += height;
			first_row = false;
		}
	}

	cairo_restore(cairo);

	if (!first_row) {
		row_y += style->margin.bottom;
	}

	surface->content_height = row_y + style->padding.bottom + border;
	int max_offset = surface->content_height - panel_height;
	if (max_offset < 0) {
		max_offset = 0;
	}
	if (surface->scroll_offset > max_offset) {
		surface->scroll_offset = max_offset;
	}

	*rendered_width = wanted_width;
	*rendered_height = surface->configured ? surface->height : style->height;
}
