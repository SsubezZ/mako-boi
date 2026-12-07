#ifndef MAKO_WAYLAND_H
#define MAKO_WAYLAND_H

#include <stdbool.h>
#include <wayland-client-protocol.h>

#define MAX_TOUCHPOINTS 10

struct mako_state;
struct mako_surface;
struct mako_action;
struct mako_notification;

struct mako_output {
	struct mako_state *state;
	uint32_t global_name;
	struct wl_output *wl_output;
	struct wl_list link; // mako_state::outputs

	char *name;
	enum wl_output_subpixel subpixel;
	int32_t scale;
	int32_t width;
	int32_t height;
	int32_t phy_width;
	int32_t phy_height;
};

struct mako_seat {
	struct mako_state *state;
	struct wl_seat *wl_seat;
	struct wl_list link; // mako_state::seats

	struct {
		struct wl_pointer *wl_pointer;
		int32_t x, y;
		uint32_t serial;
		struct mako_surface *surface;
		struct mako_surface *paused_surface;
		struct mako_notification *hovered_notification;
		struct mako_action *hovered_action;
		bool hovered_center_dismiss;
		double center_scroll_accum;
	} pointer;

	struct {
		struct wl_touch *wl_touch;
		struct {
			int32_t x, y;
			struct mako_surface *surface;
		} pts[MAX_TOUCHPOINTS];
	} touch;

	struct {
		struct wl_keyboard *wl_keyboard;
		uint32_t mods_depressed;
	} keyboard;
};

bool init_wayland(struct mako_state *state);
void finish_wayland(struct mako_state *state);
void set_dirty(struct mako_surface *surface);
void resume_surface_notifications(struct mako_seat *seat,
	struct mako_surface *surface);
char *create_xdg_activation_token(struct mako_surface *surface,
	struct mako_seat *seat, uint32_t serial);

#endif
