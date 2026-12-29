#include <assert.h>
#include <errno.h>
#include <linux/input-event-codes.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "center.h"
#include "criteria.h"
#include "mako.h"
#include "notification.h"
#include "render.h"
#include "surface.h"
#include "wayland.h"

static void noop() {
	// This space intentionally left blank
}


static void output_handle_geometry(void *data, struct wl_output *wl_output,
		int32_t x, int32_t y, int32_t phy_width, int32_t phy_height,
		int32_t subpixel, const char *make, const char *model,
		int32_t transform) {
	struct mako_output *output = data;
	output->subpixel = subpixel;
	output->phy_width = phy_width;
	output->phy_height = phy_height;
}

static void output_handle_mode(void *data, struct wl_output *wl_output,
		uint32_t flags, int32_t width, int32_t height, int32_t refresh) {
	struct mako_output *output = data;
	if (flags & WL_OUTPUT_MODE_CURRENT) {
		output->width = width;
		output->height = height;
	}
}

static void output_handle_scale(void *data, struct wl_output *wl_output,
		int32_t factor) {
	struct mako_output *output = data;
	output->scale = factor;
}

static void output_handle_name(void *data, struct wl_output *wl_output,
		const char *name) {
	struct mako_output *output = data;
	output->name = strdup(name);
}

static const struct wl_output_listener output_listener = {
	.geometry = output_handle_geometry,
	.mode = output_handle_mode,
	.done = noop,
	.scale = output_handle_scale,
	.name = output_handle_name,
	.description = noop,
};

static void send_frame(struct mako_surface *surface);

static void create_output(struct mako_state *state,
		struct wl_output *wl_output, uint32_t global_name) {
	struct mako_output *output = calloc(1, sizeof(struct mako_output));
	struct mako_surface *surface;
	bool recreate_surface = false;
	if (output == NULL) {
		fprintf(stderr, "allocation failed\n");
		return;
	}
	output->state = state;
	output->global_name = global_name;
	output->wl_output = wl_output;
	output->scale = 1;

	recreate_surface = wl_list_empty(&state->outputs);

	wl_list_insert(&state->outputs, &output->link);

	wl_output_set_user_data(wl_output, output);
	wl_output_add_listener(wl_output, &output_listener, output);
	if (recreate_surface) {
		// We had no outputs, force our surfaces to redraw
		wl_list_for_each(surface, &output->state->surfaces, link) {
			set_dirty(surface);
		}
	}
}

static void destroy_output(struct mako_output *output) {
	struct mako_surface *surface;
	wl_list_for_each(surface, &output->state->surfaces, link) {
		if (surface->surface_output == output) {
			surface->surface_output = NULL;
		}
		if (surface->layer_surface_output == output) {
			surface->layer_surface_output = NULL;
		}
	}
	wl_list_remove(&output->link);
	wl_output_destroy(output->wl_output);
	free(output->name);
	free(output);
}

static struct mako_surface *get_surface(struct mako_state *state,
		struct wl_surface *wl_surface) {
	struct mako_surface *surface;
	wl_list_for_each(surface, &state->surfaces, link) {
		if (surface->surface == wl_surface) {
			return surface;
		}
	}
	return NULL;
}

static struct mako_notification *get_notification_at(
		struct mako_surface *surface, int32_t x, int32_t y) {
	if (surface == NULL) {
		return NULL;
	}

	struct mako_state *state = surface->state;
	struct mako_notification *notif;
	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->surface == surface && notif->hotspot.width > 0 &&
				hotspot_at(&notif->hotspot, x, y)) {
			return notif;
		}
	}

	if (surface->center && state->config.center_show_history) {
		wl_list_for_each(notif, &state->history, link) {
			if (center_shows_notification(state, notif) &&
					notif->hotspot.width > 0 &&
					hotspot_at(&notif->hotspot, x, y)) {
				return notif;
			}
		}
	}

	return NULL;
}

static void touch_handle_motion(void *data, struct wl_touch *wl_touch,
		uint32_t time, int32_t id,
		wl_fixed_t surface_x, wl_fixed_t surface_y) {
	struct mako_seat *seat = data;
	if (id >= MAX_TOUCHPOINTS) {
		return;
	}
	seat->touch.pts[id].x = wl_fixed_to_int(surface_x);
	seat->touch.pts[id].y = wl_fixed_to_int(surface_y);
}

static void touch_handle_down(void *data, struct wl_touch *wl_touch,
		uint32_t serial, uint32_t time, struct wl_surface *wl_surface,
		int32_t id, wl_fixed_t surface_x, wl_fixed_t surface_y) {
	struct mako_seat *seat = data;
	if (id >= MAX_TOUCHPOINTS) {
		return;
	}
	seat->touch.pts[id].x = wl_fixed_to_int(surface_x);
	seat->touch.pts[id].y = wl_fixed_to_int(surface_y);
	seat->touch.pts[id].surface = get_surface(seat->state, wl_surface);
}

static void touch_handle_up(void *data, struct wl_touch *wl_touch,
		uint32_t serial, uint32_t time, int32_t id) {
	struct mako_seat *seat = data;

	if (id >= MAX_TOUCHPOINTS) {
		return;
	}

	const struct mako_binding_context ctx = {
		.surface = seat->touch.pts[id].surface,
		.seat = seat,
		.serial = serial,
	};

	struct mako_surface *surface = seat->touch.pts[id].surface;
	if (seat->state->center_visible && surface != NULL && surface->backdrop) {
		center_set_visible(seat->state, false);
		seat->touch.pts[id].surface = NULL;
		return;
	}
	if (surface != NULL && surface->center &&
			hotspot_at(&surface->dismiss_hotspot,
				seat->touch.pts[id].x, seat->touch.pts[id].y)) {
		center_dismiss(seat->state);
		center_set_visible(seat->state, false);
		seat->touch.pts[id].surface = NULL;
		return;
	}

	struct mako_notification *notif = get_notification_at(
		surface, seat->touch.pts[id].x, seat->touch.pts[id].y);
	if (notif != NULL) {
		// The handler may close and destroy the notification.
		notification_handle_touch(notif, seat->touch.pts[id].x,
			seat->touch.pts[id].y, &ctx);
	}

	seat->touch.pts[id].surface = NULL;
}

static void load_cursor(struct mako_state *state, uint32_t scale,
		const char *cursor_name) {
	// Don't reload the cursor if what we have already can be used.
	if (state->cursor.theme != NULL && state->cursor.scale == scale &&
			state->cursor.name != NULL &&
			strcmp(state->cursor.name, cursor_name) == 0) {
		return;
	}

	if (state->cursor.theme != NULL) {
		wl_cursor_theme_destroy(state->cursor.theme);
		// Set to NULL so it doesn't get free'd again on failure.
		state->cursor.theme = NULL;
	}

	if (state->cursor.surface == NULL) {
		state->cursor.surface = wl_compositor_create_surface(state->compositor);
	}

	const char *xcursor_theme = getenv("XCURSOR_THEME");
	state->cursor.theme = wl_cursor_theme_load(xcursor_theme, state->cursor.size * scale, state->shm);
	if (state->cursor.theme == NULL) {
		fprintf(stderr, "couldn't find a cursor theme\n");
		return;
	}
	struct wl_cursor *cursor = wl_cursor_theme_get_cursor(state->cursor.theme, cursor_name);
	if (cursor == NULL) {
		fprintf(stderr, "couldn't find cursor icon \"%s\"\n", cursor_name);
		wl_cursor_theme_destroy(state->cursor.theme);
		state->cursor.theme = NULL;
		return;
	}

	state->cursor.scale = scale;
	state->cursor.name = cursor_name;
	state->cursor.image = cursor->images[0];
	struct wl_buffer *cursor_buffer = wl_cursor_image_get_buffer(cursor->images[0]);
	wl_surface_attach(state->cursor.surface, cursor_buffer, 0, 0);
	wl_surface_set_buffer_scale(state->cursor.surface, scale);
	wl_surface_commit(state->cursor.surface);
}

static void set_pointer_cursor(struct mako_seat *seat, uint32_t serial,
		bool pointer) {
	struct mako_state *state = seat->state;
	int scale = 1;

	struct mako_surface *surface;
	wl_list_for_each(surface, &state->surfaces, link) {
		if (!surface->surface_output) {
			continue;
		}
		if (surface->surface_output->scale > scale) {
			scale = surface->surface_output->scale;
		}
	}

	if (state->cursor_shape_manager != NULL) {
		struct wp_cursor_shape_device_v1 *device =
			wp_cursor_shape_manager_v1_get_pointer(state->cursor_shape_manager,
				seat->pointer.wl_pointer);
		enum wp_cursor_shape_device_v1_shape shape = pointer ?
			WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER :
			WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
		wp_cursor_shape_device_v1_set_shape(device, serial, shape);
		wp_cursor_shape_device_v1_destroy(device);
	} else {
		load_cursor(state, scale, pointer ? "pointer" : "left_ptr");

		if (state->cursor.theme != NULL) {
			wl_pointer_set_cursor(seat->pointer.wl_pointer, serial,
				state->cursor.surface,
				state->cursor.image->hotspot_x / state->cursor.scale,
				state->cursor.image->hotspot_y / state->cursor.scale);
		}
	}
}

static void clear_action_hover(struct mako_seat *seat) {
	struct mako_action *action = seat->pointer.hovered_action;
	if (action == NULL) {
		return;
	}
	action->hover = false;
	seat->pointer.hovered_action = NULL;
	// A notification that expired may have been moved to history, which has
	// no surface to redraw.
	center_invalidate_notification(action->notification);
}

static void pause_surface_notifications(struct mako_seat *seat,
		struct mako_surface *surface) {
	if (surface == NULL) {
		return;
	}
	struct mako_state *state = seat->state;
	struct mako_notification *notif;
	begin_event_loop_timer_batch(&state->event_loop);
	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->surface == surface) {
			pause_notification_timer(notif);
		}
	}
	if (surface->center && state->config.center_show_history) {
		wl_list_for_each(notif, &state->history, link) {
			if (center_shows_notification(state, notif)) {
				pause_notification_timer(notif);
			}
		}
	}
	end_event_loop_timer_batch(&state->event_loop);
}

void resume_surface_notifications(struct mako_seat *seat,
		struct mako_surface *surface) {
	if (surface == NULL) {
		return;
	}
	struct mako_state *state = seat->state;
	struct mako_notification *notif;
	begin_event_loop_timer_batch(&state->event_loop);
	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->surface == surface) {
			resume_notification_timer(notif);
		}
	}
	if (surface->center && state->config.center_show_history) {
		wl_list_for_each(notif, &state->history, link) {
			if (center_shows_notification(state, notif)) {
				resume_notification_timer(notif);
			}
		}
	}
	end_event_loop_timer_batch(&state->event_loop);
}

static void update_pointer_hover(struct mako_seat *seat, uint32_t serial) {
	// Pause every notification on the surface while the pointer is over it,
	// not just the one directly under the cursor.
	if (seat->pointer.paused_surface != seat->pointer.surface) {
		resume_surface_notifications(seat, seat->pointer.paused_surface);
		pause_surface_notifications(seat, seat->pointer.surface);
		seat->pointer.paused_surface = seat->pointer.surface;
	}
	struct mako_notification *hovered_notif = NULL;
	struct mako_action *hovered_action = NULL;
	bool dismiss_hover = false;

	if (seat->pointer.surface != NULL) {
		struct mako_surface *surface = seat->pointer.surface;
		if (surface->center && surface->dismiss_hotspot.width > 0 &&
				hotspot_at(&surface->dismiss_hotspot, seat->pointer.x,
					seat->pointer.y)) {
			dismiss_hover = true;
		}

		if (!dismiss_hover) {
			hovered_notif = get_notification_at(surface, seat->pointer.x,
				seat->pointer.y);
			if (hovered_notif != NULL) {
				struct mako_action *action;
				wl_list_for_each(action, &hovered_notif->actions, link) {
					if (action->hotspot.width <= 0 ||
							action->hotspot.height <= 0) {
						continue;
					}
					if (hotspot_at(&action->hotspot, seat->pointer.x,
							seat->pointer.y)) {
						hovered_action = action;
						break;
					}
				}
			}
		}
	}

	if (dismiss_hover != seat->pointer.hovered_center_dismiss) {
		seat->pointer.hovered_center_dismiss = dismiss_hover;
		if (seat->pointer.surface != NULL) {
			set_dirty(seat->pointer.surface);
		}
	}

	if (hovered_notif != seat->pointer.hovered_notification) {
		// Timer pausing is handled globally for the whole surface, so do
		// not resume/pause individual notifications here.
		seat->pointer.hovered_notification = hovered_notif;
	}

	if (hovered_action == seat->pointer.hovered_action) {
		bool pointer = dismiss_hover || (hovered_action != NULL &&
			hovered_action->notification->style.action_button_hover_pointer);
		set_pointer_cursor(seat, serial, pointer);
		return;
	}

	clear_action_hover(seat);
	seat->pointer.hovered_action = hovered_action;

	if (hovered_action != NULL) {
		hovered_action->hover = true;
		center_invalidate_notification(hovered_action->notification);
	}

	bool pointer = dismiss_hover || (hovered_action != NULL &&
		hovered_action->notification->style.action_button_hover_pointer);
	set_pointer_cursor(seat, serial, pointer);
}

static void pointer_handle_enter(void *data, struct wl_pointer *wl_pointer,
		uint32_t serial, struct wl_surface *wl_surface,
		wl_fixed_t surface_x, wl_fixed_t surface_y) {
	struct mako_seat *seat = data;
	struct mako_state *state = seat->state;

	seat->pointer.x = wl_fixed_to_int(surface_x);
	seat->pointer.y = wl_fixed_to_int(surface_y);
	seat->pointer.serial = serial;
	seat->pointer.surface = get_surface(state, wl_surface);

	set_pointer_cursor(seat, serial, false);
	update_pointer_hover(seat,serial);
}

static void pointer_handle_leave(void *data, struct wl_pointer *wl_pointer,
		uint32_t serial, struct wl_surface *wl_surface) {
	struct mako_seat *seat = data;
	seat->pointer.serial = serial;
	if (seat->pointer.hovered_center_dismiss &&
			seat->pointer.surface != NULL) {
		set_dirty(seat->pointer.surface);
	}
	seat->pointer.hovered_center_dismiss = false;
	seat->pointer.surface = NULL;
	update_pointer_hover(seat,serial);
}

static void pointer_handle_motion(void *data, struct wl_pointer *wl_pointer,
		uint32_t time, wl_fixed_t surface_x, wl_fixed_t surface_y) {
	struct mako_seat *seat = data;
	seat->pointer.x = wl_fixed_to_int(surface_x);
	seat->pointer.y = wl_fixed_to_int(surface_y);
	update_pointer_hover(seat,seat->pointer.serial);
}

static void pointer_handle_button(void *data, struct wl_pointer *wl_pointer,
		uint32_t serial, uint32_t time, uint32_t button,
		uint32_t button_state) {
	struct mako_seat *seat = data;
	struct mako_state *state = seat->state;

	seat->pointer.serial = serial;
	// The action may close the notification, so drop the hover reference
	// before invoking anything. update_pointer_hover re-detects it afterwards.
	clear_action_hover(seat);
	if (button_state != WL_POINTER_BUTTON_STATE_RELEASED) {
		update_pointer_hover(seat, serial);
		return;
	}

	const struct mako_binding_context ctx = {
		.surface = seat->pointer.surface,
		.seat = seat,
		.serial = serial,
	};

	struct mako_surface *surface = seat->pointer.surface;
	if (state->center_visible && surface != NULL && surface->backdrop) {
		center_set_visible(state, false);
		update_pointer_hover(seat, serial);
		return;
	}
	if (state->center_visible && (surface == NULL || !surface->center)) {
		center_set_visible(state, false);
	}
	if (surface != NULL && surface->center &&
			hotspot_at(&surface->dismiss_hotspot, seat->pointer.x,
				seat->pointer.y)) {
		center_dismiss(state);
		center_set_visible(state, false);
		update_pointer_hover(seat, serial);
		return;
	}

	struct mako_notification *notif = get_notification_at(surface,
		seat->pointer.x, seat->pointer.y);
	if (notif != NULL) {
		// The handler may close and destroy the notification. Closing marks
		// the center dirty, so don't touch notif afterwards.
		notification_handle_button(notif, button, button_state,
			seat->pointer.x, seat->pointer.y, &ctx);
	}

	update_pointer_hover(seat,serial);
}

static void pointer_handle_axis(void *data, struct wl_pointer *wl_pointer,
		uint32_t time, uint32_t axis, wl_fixed_t value) {
	struct mako_seat *seat = data;
	if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL ||
			seat->pointer.surface == NULL) {
		return;
	}

	double lines = wl_fixed_to_double(value) / 10.0;
	struct mako_surface *surface = seat->pointer.surface;
	if (surface->center) {
		seat->pointer.center_scroll_accum +=
			lines * seat->state->config.center_scroll_step;
	} else {
		seat->pointer.center_scroll_accum += lines * 40;
	}
	int amount = (int)seat->pointer.center_scroll_accum;
	seat->pointer.center_scroll_accum -= amount;
	center_scroll(surface, amount);
}

static const struct wl_pointer_listener pointer_listener = {
	.enter = pointer_handle_enter,
	.leave = pointer_handle_leave,
	.motion = pointer_handle_motion,
	.button = pointer_handle_button,
	.axis = pointer_handle_axis,
};

static const struct wl_touch_listener touch_listener = {
	.down = touch_handle_down,
	.up = touch_handle_up,
	.motion = touch_handle_motion,
	.frame = noop,
	.cancel = noop,
	.shape = noop,
	.orientation = noop,
};

// wl_keyboard modifiers: the first bit is Shift.
#define MAKO_MOD_SHIFT 1

static void keyboard_handle_key(void *data, struct wl_keyboard *wl_keyboard,
		uint32_t serial, uint32_t time, uint32_t key,
		uint32_t state) {
	struct mako_seat *seat = data;
	if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
		return;
	}
	if (!seat->state->center_visible) {
		return;
	}
	if (key == KEY_ESC) {
		center_set_visible(seat->state, false);
	} else if (key == KEY_C &&
			(seat->keyboard.mods_depressed & MAKO_MOD_SHIFT)) {
		// Match the center's Dismiss button: clear the center, then close it.
		center_dismiss(seat->state);
		center_set_visible(seat->state, false);
	}
}

static void keyboard_handle_modifiers(void *data,
		struct wl_keyboard *wl_keyboard, uint32_t serial,
		uint32_t mods_depressed, uint32_t mods_latched,
		uint32_t mods_locked, uint32_t group) {
	struct mako_seat *seat = data;
	seat->keyboard.mods_depressed = mods_depressed;
}

static const struct wl_keyboard_listener keyboard_listener = {
	.keymap = noop,
	.enter = noop,
	.leave = noop,
	.key = keyboard_handle_key,
	.modifiers = keyboard_handle_modifiers,
	.repeat_info = noop,
};

static void seat_handle_capabilities(void *data, struct wl_seat *wl_seat,
		uint32_t capabilities) {
	struct mako_seat *seat = data;

	if (seat->pointer.wl_pointer != NULL) {
		wl_pointer_release(seat->pointer.wl_pointer);
		seat->pointer.wl_pointer = NULL;
	}
	if (capabilities & WL_SEAT_CAPABILITY_POINTER) {
		seat->pointer.wl_pointer = wl_seat_get_pointer(wl_seat);
		wl_pointer_add_listener(seat->pointer.wl_pointer,
			&pointer_listener, seat);
	}
	if (seat->touch.wl_touch != NULL) {
		wl_touch_release(seat->touch.wl_touch);
		seat->touch.wl_touch = NULL;
	}
	if (capabilities & WL_SEAT_CAPABILITY_TOUCH) {
		seat->touch.wl_touch = wl_seat_get_touch(wl_seat);
		wl_touch_add_listener(seat->touch.wl_touch,
			&touch_listener, seat);
	}
	if (seat->keyboard.wl_keyboard != NULL) {
		wl_keyboard_release(seat->keyboard.wl_keyboard);
		seat->keyboard.wl_keyboard = NULL;
	}
	if (capabilities & WL_SEAT_CAPABILITY_KEYBOARD) {
		seat->keyboard.wl_keyboard = wl_seat_get_keyboard(wl_seat);
		wl_keyboard_add_listener(seat->keyboard.wl_keyboard,
			&keyboard_listener, seat);
	}
}

static const struct wl_seat_listener seat_listener = {
	.capabilities = seat_handle_capabilities,
	.name = noop,
};

static void create_seat(struct mako_state *state, struct wl_seat *wl_seat) {
	struct mako_seat *seat = calloc(1, sizeof(struct mako_seat));
	if (seat == NULL) {
		fprintf(stderr, "allocation failed\n");
		return;
	}
	seat->state = state;
	seat->wl_seat = wl_seat;
	wl_list_insert(&state->seats, &seat->link);
	wl_seat_add_listener(wl_seat, &seat_listener, seat);
}

static void destroy_seat(struct mako_seat *seat) {
	wl_list_remove(&seat->link);
	wl_seat_release(seat->wl_seat);
	if (seat->pointer.wl_pointer) {
		wl_pointer_release(seat->pointer.wl_pointer);
	}
	if (seat->keyboard.wl_keyboard) {
		wl_keyboard_release(seat->keyboard.wl_keyboard);
	}
	free(seat);
}

static void surface_handle_enter(void *data, struct wl_surface *surface,
		struct wl_output *wl_output) {
	struct mako_surface *msurface = data;
	// Don't bother keeping a list of outputs, a layer surface can only be on
	// one output a a time
	msurface->surface_output = wl_output_get_user_data(wl_output);
	set_dirty(msurface);
}

static void surface_handle_leave(void *data, struct wl_surface *surface,
		struct wl_output *wl_output) {
	struct mako_surface *msurface = data;
	msurface->surface_output = NULL;
}

static const struct wl_surface_listener surface_listener = {
	.enter = surface_handle_enter,
	.leave = surface_handle_leave,
};


static void schedule_frame_and_commit(struct mako_surface *state);

static void layer_surface_handle_configure(void *data,
		struct zwlr_layer_surface_v1 *surface,
		uint32_t serial, uint32_t width, uint32_t height) {
	struct mako_surface *msurface = data;

	zwlr_layer_surface_v1_ack_configure(surface, serial);

	if (msurface->configured &&
			msurface->width == (int32_t) width &&
			msurface->height == (int32_t) height) {
		wl_surface_commit(msurface->surface);
		return;
	}

	msurface->configured = true;
	msurface->width = width;
	msurface->height = height;

	send_frame(msurface);
}

static void layer_surface_handle_closed(void *data,
		struct zwlr_layer_surface_v1 *surface) {
	struct mako_surface *msurface = data;

	zwlr_layer_surface_v1_destroy(msurface->layer_surface);
	msurface->layer_surface = NULL;

	wl_surface_destroy(msurface->surface);
	msurface->surface = NULL;

	if (msurface->frame_callback) {
		wl_callback_destroy(msurface->frame_callback);
		msurface->frame_callback = NULL;
		msurface->dirty = true;
	}

	if (msurface->configured) {
		msurface->configured = false;
		msurface->width = msurface->height = 0;
		msurface->height_fill = false;
		msurface->dirty = true;
	}

	if (msurface->dirty) {
		schedule_frame_and_commit(msurface);
	}
}

static const struct zwlr_layer_surface_v1_listener layer_surface_listener = {
	.configure = layer_surface_handle_configure,
	.closed = layer_surface_handle_closed,
};


static uint32_t toplevel_state_mask(struct wl_array *states) {
	uint32_t mask = 0;
	uint32_t *state;
	wl_array_for_each(state, states) {
		if (*state < 32) {
			mask |= 1u << *state;
		}
	}
	return mask;
}

static bool toplevel_on_output(struct mako_toplevel *toplevel,
		struct wl_output *wl_output) {
	if (wl_output == NULL) {
		return false;
	}
	struct wl_output **out;
	wl_array_for_each(out, &toplevel->outputs) {
		if (*out == wl_output) {
			return true;
		}
	}
	return false;
}

static void remove_toplevel_output(struct mako_toplevel *toplevel,
		struct wl_output *wl_output) {
	struct wl_output **out;
	size_t i = 0;
	wl_array_for_each(out, &toplevel->outputs) {
		if (*out == wl_output) {
			size_t elem = sizeof(*out);
			size_t remaining = toplevel->outputs.size - (i + 1) * elem;
			if (remaining > 0) {
				memmove((uint8_t *)toplevel->outputs.data + i * elem,
					(uint8_t *)toplevel->outputs.data + (i + 1) * elem,
					remaining);
			}
			toplevel->outputs.size -= elem;
			return;
		}
		++i;
	}
}

static bool fullscreen_on_output(struct mako_state *state,
		struct mako_output *output) {
	if (!state->config.fullscreen_ignore_exclusive_zone ||
			state->active_fullscreen_toplevel == NULL) {
		return false;
	}
	if (output == NULL) {
		return true;
	}
	return toplevel_on_output(state->active_fullscreen_toplevel,
		output->wl_output);
}

static int32_t surface_exclusive_zone(struct mako_state *state,
		struct mako_surface *surface) {
	struct mako_output *output = surface->layer_surface_output != NULL ?
		surface->layer_surface_output : surface->surface_output;
	if (fullscreen_on_output(state, output)) {
		return -1;
	}
	if (surface->center || surface->backdrop) {
		return state->config.center_style.exclusive_zone;
	}
	return state->config.superstyle.exclusive_zone;
}

static void update_surface_exclusive_zone(struct mako_state *state,
		struct mako_surface *surface) {
	if (surface->layer_surface == NULL) {
		// The cached value belongs to the layer surface that was just
		// destroyed. A newly created layer surface starts with a default
		// zone of 0, so force the next update to send the requested zone.
		surface->exclusive_zone = INT32_MIN;
		return;
	}
	int32_t zone = surface_exclusive_zone(state, surface);
	if (surface->exclusive_zone == zone) {
		return;
	}
	surface->exclusive_zone = zone;
	zwlr_layer_surface_v1_set_exclusive_zone(surface->layer_surface, zone);
}

static void update_fullscreen_state(struct mako_state *state) {
	uint32_t activated_bit =
		1u << ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED;
	uint32_t fullscreen_bit =
		1u << ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN;

	struct mako_toplevel *toplevel, *activated = NULL;
	struct mako_toplevel *activated_fullscreen = NULL;
	wl_list_for_each(toplevel, &state->toplevels, link) {
		if (!(toplevel->states & activated_bit)) {
			continue;
		}
		if (activated == NULL) {
			activated = toplevel;
		}
		if (toplevel->states & fullscreen_bit) {
			activated_fullscreen = toplevel;
			break;
		}
	}
	if (activated_fullscreen != NULL) {
		activated = activated_fullscreen;
	}
	if (activated != NULL) {
		state->last_activated_toplevel = activated;
		state->active_fullscreen_toplevel =
			(activated->states & fullscreen_bit) ? activated : NULL;
	} else {
		// No toplevel is activated because focus moved to one of our layer
		// surfaces (e.g. the notification center). Use the last focused
		// toplevel so entering or leaving fullscreen still updates our
		// exclusive zones while the center has focus.
		struct mako_toplevel *candidate = state->last_activated_toplevel;
		state->active_fullscreen_toplevel =
			(candidate != NULL && (candidate->states & fullscreen_bit)) ?
			candidate : NULL;
	}

	struct mako_surface *surface;
	wl_list_for_each(surface, &state->surfaces, link) {
		if (surface->layer_surface == NULL) {
			continue;
		}
		int32_t zone = surface_exclusive_zone(state, surface);
		if (surface->exclusive_zone == zone) {
			continue;
		}
		surface->exclusive_zone = zone;
		zwlr_layer_surface_v1_set_exclusive_zone(surface->layer_surface, zone);
		set_dirty(surface);
	}
}

static void toplevel_handle_state(void *data,
		struct zwlr_foreign_toplevel_handle_v1 *handle,
		struct wl_array *states) {
	struct mako_toplevel *toplevel = data;
	toplevel->states = toplevel_state_mask(states);
	update_fullscreen_state(toplevel->state);
}

static void toplevel_handle_closed(void *data,
		struct zwlr_foreign_toplevel_handle_v1 *handle) {
	struct mako_toplevel *toplevel = data;
	struct mako_state *state = toplevel->state;
	if (state->active_fullscreen_toplevel == toplevel) {
		state->active_fullscreen_toplevel = NULL;
	}
	if (state->last_activated_toplevel == toplevel) {
		state->last_activated_toplevel = NULL;
	}
	wl_list_remove(&toplevel->link);
	wl_array_release(&toplevel->outputs);
	zwlr_foreign_toplevel_handle_v1_destroy(handle);
	free(toplevel);
	update_fullscreen_state(state);
}

static void toplevel_handle_output_enter(void *data,
		struct zwlr_foreign_toplevel_handle_v1 *handle,
		struct wl_output *output) {
	struct mako_toplevel *toplevel = data;
	if (!toplevel_on_output(toplevel, output)) {
		struct wl_output **entry =
			wl_array_add(&toplevel->outputs, sizeof(*entry));
		if (entry != NULL) {
			*entry = output;
		}
	}
	update_fullscreen_state(toplevel->state);
}

static void toplevel_handle_output_leave(void *data,
		struct zwlr_foreign_toplevel_handle_v1 *handle,
		struct wl_output *output) {
	struct mako_toplevel *toplevel = data;
	remove_toplevel_output(toplevel, output);
	update_fullscreen_state(toplevel->state);
}

static const struct zwlr_foreign_toplevel_handle_v1_listener toplevel_listener = {
	.title = noop,
	.app_id = noop,
	.output_enter = toplevel_handle_output_enter,
	.output_leave = toplevel_handle_output_leave,
	.state = toplevel_handle_state,
	.done = noop,
	.closed = toplevel_handle_closed,
	.parent = noop,
};

static void destroy_toplevel(struct mako_toplevel *toplevel) {
	if (toplevel->state->active_fullscreen_toplevel == toplevel) {
		toplevel->state->active_fullscreen_toplevel = NULL;
	}
	if (toplevel->state->last_activated_toplevel == toplevel) {
		toplevel->state->last_activated_toplevel = NULL;
	}
	wl_list_remove(&toplevel->link);
	wl_array_release(&toplevel->outputs);
	zwlr_foreign_toplevel_handle_v1_destroy(toplevel->handle);
	free(toplevel);
}

static void foreign_toplevel_manager_handle_toplevel(void *data,
		struct zwlr_foreign_toplevel_manager_v1 *manager,
		struct zwlr_foreign_toplevel_handle_v1 *handle) {
	struct mako_state *state = data;
	struct mako_toplevel *toplevel = calloc(1, sizeof(*toplevel));
	if (toplevel == NULL) {
		return;
	}
	toplevel->state = state;
	toplevel->handle = handle;
	wl_array_init(&toplevel->outputs);
	wl_list_insert(&state->toplevels, &toplevel->link);
	zwlr_foreign_toplevel_handle_v1_add_listener(handle,
		&toplevel_listener, toplevel);
}

static void foreign_toplevel_manager_handle_finished(void *data,
		struct zwlr_foreign_toplevel_manager_v1 *manager) {
	struct mako_state *state = data;
	struct mako_toplevel *toplevel, *tmp;
	wl_list_for_each_safe(toplevel, tmp, &state->toplevels, link) {
		destroy_toplevel(toplevel);
	}
	zwlr_foreign_toplevel_manager_v1_destroy(manager);
	state->foreign_toplevel_manager = NULL;
	update_fullscreen_state(state);
}

static const struct zwlr_foreign_toplevel_manager_v1_listener
		foreign_toplevel_manager_listener = {
	.toplevel = foreign_toplevel_manager_handle_toplevel,
	.finished = foreign_toplevel_manager_handle_finished,
};

static void handle_global(void *data, struct wl_registry *registry,
		uint32_t name, const char *interface, uint32_t version) {
	struct mako_state *state = data;

	if (strcmp(interface, wl_compositor_interface.name) == 0) {
		state->compositor = wl_registry_bind(registry, name,
			&wl_compositor_interface, 4);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		state->shm = wl_registry_bind(registry, name,
			&wl_shm_interface, 1);
	} else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
		state->layer_shell = wl_registry_bind(registry, name,
			&zwlr_layer_shell_v1_interface, 1);
	} else if (strcmp(interface,
			zwlr_foreign_toplevel_manager_v1_interface.name) == 0) {
		if (state->foreign_toplevel_manager == NULL) {
			state->foreign_toplevel_manager = wl_registry_bind(registry,
				name, &zwlr_foreign_toplevel_manager_v1_interface,
				version < 3 ? version : 3);
			zwlr_foreign_toplevel_manager_v1_add_listener(
				state->foreign_toplevel_manager,
				&foreign_toplevel_manager_listener, state);
		}
	} else if (strcmp(interface, wl_seat_interface.name) == 0) {
		struct wl_seat *seat =
			wl_registry_bind(registry, name, &wl_seat_interface, 3);
		create_seat(state, seat);
	} else if (strcmp(interface, wl_output_interface.name) == 0) {
		struct wl_output *output =
			wl_registry_bind(registry, name, &wl_output_interface, 4);
		create_output(state, output, name);
	} else if (strcmp(interface, xdg_activation_v1_interface.name) == 0) {
		state->xdg_activation = wl_registry_bind(registry, name,
			&xdg_activation_v1_interface, 1);
	} else if (strcmp(interface, wp_cursor_shape_manager_v1_interface.name) == 0) {
		state->cursor_shape_manager = wl_registry_bind(registry, name,
			&wp_cursor_shape_manager_v1_interface, 1);
	}
}

static void handle_global_remove(void *data, struct wl_registry *registry,
		uint32_t name) {
	struct mako_state *state = data;

	struct mako_output *output, *tmp;
	wl_list_for_each_safe(output, tmp, &state->outputs, link) {
		if (output->global_name == name) {
			destroy_output(output);
			break;
		}
	}
}

static const struct wl_registry_listener registry_listener = {
	.global = handle_global,
	.global_remove = handle_global_remove,
};

bool init_wayland(struct mako_state *state) {
	wl_list_init(&state->outputs);
	wl_list_init(&state->seats);
	wl_list_init(&state->toplevels);

	state->display = wl_display_connect(NULL);
	if (state->display == NULL) {
		fprintf(stderr, "failed to create display\n");
		return false;
	}

	state->registry = wl_display_get_registry(state->display);
	wl_registry_add_listener(state->registry, &registry_listener, state);

	if (wl_display_roundtrip(state->display) < 0) {
		fprintf(stderr, "wl_display_roundtrip() failed\n");
		return false;
	}

	if (state->compositor == NULL) {
		fprintf(stderr, "compositor doesn't support wl_compositor\n");
		return false;
	}
	if (state->shm == NULL) {
		fprintf(stderr, "compositor doesn't support wl_shm\n");
		return false;
	}
	if (state->layer_shell == NULL) {
		fprintf(stderr, "compositor doesn't support zwlr_layer_shell_v1\n");
		return false;
	}

	// Second roundtrip to get output metadata
	if (wl_display_roundtrip(state->display) < 0) {
		fprintf(stderr, "wl_display_roundtrip() failed\n");
		return false;
	}

	// Set up the cursor. It needs a wl_surface with the cursor loaded into it.
	// If one of these fail, mako will work fine without the cursor being able to change.
	const char *cursor_size_env = getenv("XCURSOR_SIZE");
	int cursor_size = 24;
	if (cursor_size_env != NULL) {
		errno = 0;
		char *end;
		int temp_size = (int)strtol(cursor_size_env, &end, 10);
		if (errno == 0 && cursor_size_env[0] != 0 && end[0] == 0 && temp_size > 0) {
			cursor_size = temp_size;
		} else {
			fprintf(stderr, "Error: XCURSOR_SIZE is invalid\n");
		}
	}

	state->cursor.size = cursor_size;

	return true;
}

void finish_wayland(struct mako_state *state) {
	struct mako_surface *surface, *stmp;
	wl_list_for_each_safe(surface, stmp, &state->surfaces, link) {
		destroy_surface(surface);
	}

	struct mako_output *output, *output_tmp;
	wl_list_for_each_safe(output, output_tmp, &state->outputs, link) {
		destroy_output(output);
	}

	struct mako_seat *seat, *seat_tmp;
	wl_list_for_each_safe(seat, seat_tmp, &state->seats, link) {
		destroy_seat(seat);
	}

	struct mako_toplevel *toplevel, *toplevel_tmp;
	wl_list_for_each_safe(toplevel, toplevel_tmp, &state->toplevels, link) {
		destroy_toplevel(toplevel);
	}
	if (state->foreign_toplevel_manager != NULL) {
		zwlr_foreign_toplevel_manager_v1_destroy(
			state->foreign_toplevel_manager);
	}
	if (state->xdg_activation != NULL) {
		xdg_activation_v1_destroy(state->xdg_activation);
	}
	if (state->cursor_shape_manager != NULL) {
		wp_cursor_shape_manager_v1_destroy(state->cursor_shape_manager);
	}

	if (state->cursor.theme != NULL) {
		wl_cursor_theme_destroy(state->cursor.theme);
		wl_surface_destroy(state->cursor.surface);
	}

	zwlr_layer_shell_v1_destroy(state->layer_shell);
	wl_compositor_destroy(state->compositor);
	wl_shm_destroy(state->shm);
	wl_registry_destroy(state->registry);
	wl_display_disconnect(state->display);
}

static struct wl_region *get_input_region(struct mako_surface *surface) {
	struct wl_region *region =
		wl_compositor_create_region(surface->state->compositor);

	if (surface->backdrop || surface->center) {
		wl_region_add(region, 0, 0, surface->width, surface->height);
		return region;
	}

	struct mako_notification *notif;
	wl_list_for_each(notif, &surface->state->notifications, link) {
		struct mako_hotspot *hotspot = &notif->hotspot;
		if (notif->surface == surface) {
			wl_region_add(region, hotspot->x, hotspot->y,
				hotspot->width, hotspot->height);
		}
	}

	return region;
}

static struct mako_output *get_configured_output(struct mako_surface *surface) {
	const char *output_name = surface->configured_output;
	if (strcmp(output_name, "") == 0) {
		return NULL;
	}

	struct mako_output *output;
	wl_list_for_each(output, &surface->state->outputs, link) {
		if (output->name != NULL && strcmp(output->name, output_name) == 0) {
			return output;
		}
	}

	return NULL;
}

static void schedule_frame_and_commit(struct mako_surface *surface);

// Draw and commit a new frame.
static void send_frame(struct mako_surface *surface) {
	struct mako_state *state = surface->state;

	if (wl_list_empty(&state->outputs)) {
		surface->dirty = false;
		return;
	}

	int scale = 1;
	if (surface->surface_output != NULL) {
		scale = surface->surface_output->scale;
	}

	if (surface->backdrop && !surface->configured) {
		struct mako_output *output = get_configured_output(surface);
		if (surface->layer_surface == NULL) {
			struct wl_output *wl_output = NULL;
			if (output != NULL) {
				wl_output = output->wl_output;
			}
			surface->surface = wl_compositor_create_surface(state->compositor);
			wl_surface_add_listener(surface->surface, &surface_listener, surface);
			surface->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
				state->layer_shell, surface->surface, wl_output,
				surface->layer, "mako-backdrop");
			zwlr_layer_surface_v1_add_listener(surface->layer_surface,
				&layer_surface_listener, surface);
			surface->layer_surface_output = output;
			surface->exclusive_zone = INT32_MIN;
		}
		zwlr_layer_surface_v1_set_size(surface->layer_surface, 0, 0);
		zwlr_layer_surface_v1_set_anchor(surface->layer_surface,
			ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
			ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
			ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
			ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
		update_surface_exclusive_zone(state, surface);
		zwlr_layer_surface_v1_set_margin(surface->layer_surface, 0, 0, 0, 0);
		wl_surface_commit(surface->surface);
		surface->dirty = false;
		return;
	}

	update_surface_exclusive_zone(state, surface);

	surface->current_buffer =
		get_next_buffer(state->shm, surface->buffers,
		surface->width * scale, surface->height * scale);
	if (surface->current_buffer == NULL) {
		fprintf(stderr, "no buffer available\n");
		return;
	}

	struct mako_output *output = get_configured_output(surface);
	int width = 0, height = 0;
	if (surface->backdrop) {
		cairo_t *cairo = surface->current_buffer->cairo;
		cairo_save(cairo);
		cairo_set_source_rgba(cairo, 0, 0, 0, 0);
		cairo_set_operator(cairo, CAIRO_OPERATOR_SOURCE);
		cairo_paint(cairo);
		cairo_restore(cairo);
		width = surface->width;
		height = surface->height;
	} else if (surface->center) {
		render_center(surface, surface->current_buffer, scale, &width, &height);
	} else {
		render(surface, surface->current_buffer, scale, &width, &height);
	}

	// There are two cases where we want to tear down the surface: zero
	// notifications (height = 0) or moving between outputs.
	if (height == 0 || surface->layer_surface_output != output) {
		if (surface->layer_surface != NULL) {
			zwlr_layer_surface_v1_destroy(surface->layer_surface);
			surface->layer_surface = NULL;
		}
		if (surface->frame_callback != NULL) {
			wl_callback_destroy(surface->frame_callback);
			surface->frame_callback = NULL;
		}
		if (surface->surface != NULL) {
			wl_surface_destroy(surface->surface);
			surface->surface = NULL;
		}
		surface->width = surface->height = 0;
		surface->surface_output = NULL;
		surface->configured = false;
		surface->height_fill = false;
	}

	// If there are no notifications, there's no point in recreating the
	// surface right now.
	if (height == 0) {
		surface->dirty = false;
		return;
	}

	// If we've made it here, there is something to draw. If the surface
	// doesn't exist (this is the first notification, or we moved to a
	// different output), we need to create it.
	if (surface->layer_surface == NULL) {
		struct wl_output *wl_output = NULL;
		if (output != NULL) {
			wl_output = output->wl_output;
		}
		surface->layer_surface_output = output;

		surface->surface = wl_compositor_create_surface(state->compositor);
		wl_surface_add_listener(surface->surface, &surface_listener, surface);

		surface->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
			state->layer_shell, surface->surface, wl_output,
			surface->layer, surface->center ? "mako-center" : "notifications");
		zwlr_layer_surface_v1_add_listener(surface->layer_surface,
			&layer_surface_listener, surface);
		surface->exclusive_zone = INT32_MIN;

		// Because we're creating a new surface, we aren't going to draw
		// anything into it during this call. We don't know what size the
		// surface will be until we've asked the compositor for what we want
		// and it has responded with what it actually gave us. We also know
		// that the height we would _like_ to draw (greater than zero, or we
		// would have bailed already) is different from our state->height
		// (which has to be zero here), so we can fall through to the next
		// block to let it set the size for us.
	}

	assert(surface->layer_surface);

	// We now want to resize the surface if it isn't the right size. If the
	// surface is brand new, it doesn't even have a size yet. If it already
	// exists, we might need to resize if the list of notifications has changed
	// since the last time we drew.
	struct mako_style *style = surface->center ?
		&state->config.center_style : &state->config.superstyle;
	uint32_t anchor = surface->anchor;
	int requested_height = height;
	bool fill_height = false;

	if (surface->center && (state->config.center_fit_height ||
			state->config.center_full_height)) {
		// Let the compositor stretch the center to the full output
		// height, ignoring center-height.
		anchor |= ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
			ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
		requested_height = 0;
	} else if (!surface->center && !surface->backdrop) {
		// Toasts are drawn from the top of the surface. For top-anchored
		// toasts, stretch the surface to the usable output height so a stack
		// taller than the screen scrolls instead of growing past the bottom
		// edge. Other anchors keep their natural size until the content no
		// longer fits.
		int available_height = 0;
		if (surface->surface_output != NULL) {
			available_height = surface->surface_output->height;
		}
		if ((surface->anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP) ||
				(available_height > 0 && height > available_height)) {
			anchor |= ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
				ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
			requested_height = 0;
			fill_height = true;
		}
	}

	bool size_ok = surface->configured &&
		surface->width == width &&
		surface->height_fill == fill_height &&
		(fill_height || surface->height == height);
	if (!size_ok) {
		zwlr_layer_surface_v1_set_size(surface->layer_surface, width,
			requested_height);
		zwlr_layer_surface_v1_set_anchor(surface->layer_surface, anchor);
		if (surface->center) {
			zwlr_layer_surface_v1_set_keyboard_interactivity(
				surface->layer_surface, 1);
		}
		update_surface_exclusive_zone(state, surface);
		zwlr_layer_surface_v1_set_margin(surface->layer_surface,
			style->outer_margin.top, style->outer_margin.right,
			style->outer_margin.bottom, style->outer_margin.left);
		wl_surface_commit(surface->surface);
		surface->height_fill = fill_height;

		// Now we're going to bail without drawing anything. This gives the
		// compositor a chance to create the surface and tell us what size we
		// were actually granted, which may be smaller than what we asked for
		// depending on the screen size and layout of other layer surfaces.
		// This information is provided in layer_surface_handle_configure,
		// which will then call send_frame again. When that call happens, the
		// layer surface will exist and the height will hopefully match what
		// we asked for. That means we won't return here, and will actually
		// draw into the surface down below.
		// TODO: If the compositor doesn't send a configure with the size we
		// requested, we'll enter an infinite loop. We need to keep track of
		// the fact that a request was sent separately from what height we are.
		return;
	}

	assert(surface->configured);

	// Yay we can finally draw something!
	struct wl_region *input_region = get_input_region(surface);
	wl_surface_set_input_region(surface->surface, input_region);
	wl_region_destroy(input_region);

	wl_surface_set_buffer_scale(surface->surface, scale);
	wl_surface_damage_buffer(surface->surface, 0, 0, INT32_MAX, INT32_MAX);
	wl_surface_attach(surface->surface, surface->current_buffer->buffer, 0, 0);
	surface->current_buffer->busy = true;

	// Schedule a frame in case the state becomes dirty again
	schedule_frame_and_commit(surface);

	surface->dirty = false;

	// render() had to clamp the scroll offset after drawing, so redraw once
	// the scheduled frame arrives.
	if (surface->clamp_redraw) {
		surface->clamp_redraw = false;
		surface->dirty = true;
	}
}

static void frame_handle_done(void *data, struct wl_callback *callback,
		uint32_t time) {
	struct mako_surface *surface = data;

	if (surface->frame_callback) {
		wl_callback_destroy(surface->frame_callback);
		surface->frame_callback = NULL;
	}

	// Only draw again if we need to
	if (surface->dirty) {
		send_frame(surface);
	}
}

static const struct wl_callback_listener frame_listener = {
	.done = frame_handle_done,
};

static void schedule_frame_and_commit(struct mako_surface *surface) {
	if (surface->frame_callback) {
		return;
	}
	if (surface->surface == NULL) {
		// We don't yet have a surface, create it immediately
		send_frame(surface);
		return;
	}
	surface->frame_callback = wl_surface_frame(surface->surface);
	wl_callback_add_listener(surface->frame_callback, &frame_listener, surface);
	wl_surface_commit(surface->surface);
}

void set_dirty(struct mako_surface *surface) {
	if (surface == NULL) {
		return;
	}
	if (surface->dirty) {
		return;
	}
	surface->dirty = true;
	schedule_frame_and_commit(surface);
}

static void activation_token_handle_done(void *data,
		struct xdg_activation_token_v1 *token, const char *token_str) {
	char **out = data;
	*out = strdup(token_str);
}

static const struct xdg_activation_token_v1_listener activation_token_listener = {
	.done = activation_token_handle_done,
};

char *create_xdg_activation_token(struct mako_surface *surface,
		struct mako_seat *seat, uint32_t serial) {
	struct mako_state *state = seat->state;
	if (state->xdg_activation == NULL) {
		return NULL;
	}

	char *token_str = NULL;
	struct xdg_activation_token_v1 *token =
		xdg_activation_v1_get_activation_token(state->xdg_activation);
	xdg_activation_token_v1_add_listener(token, &activation_token_listener,
		&token_str);
	xdg_activation_token_v1_set_serial(token, serial, seat->wl_seat);
	xdg_activation_token_v1_set_surface(token, surface->surface);
	xdg_activation_token_v1_commit(token);

	while (wl_display_dispatch(state->display) >= 0 && token_str == NULL) {
		// This space is intentionally left blank
	}

	xdg_activation_token_v1_destroy(token);

	return token_str;
}
