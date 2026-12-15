#include <stdlib.h>

#include "center.h"
#include "config.h"
#include "criteria.h"
#include "dbus.h"
#include "mako.h"
#include "notification.h"
#include "surface.h"
#include "wayland.h"

bool center_is_visible(struct mako_state *state) {
	return state->center_visible;
}

struct mako_surface *center_get_surface(struct mako_state *state, bool create) {
	if (state->center_surface != NULL) {
		return state->center_surface;
	}
	if (!create) {
		return NULL;
	}

	struct mako_style *style = &state->config.center_style;
	struct mako_surface *surface = create_surface(state, style->output,
		style->layer, style->anchor);
	if (surface == NULL) {
		return NULL;
	}

	surface->center = true;
	surface->scroll_offset = 0;
	surface->content_height = 0;
	state->center_surface = surface;
	set_dirty(surface);
	return surface;
}

void center_ensure_backdrop(struct mako_state *state) {
	if (state->center_backdrop != NULL) {
		return;
	}

	struct mako_style *style = &state->config.center_style;
	struct mako_surface *backdrop = create_surface(state, style->output,
		style->layer,
		ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
		ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
		ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
		ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
	if (backdrop != NULL) {
		backdrop->backdrop = true;
		state->center_backdrop = backdrop;
		set_dirty(backdrop);
	}
}

void center_set_dirty(struct mako_state *state) {
	if (state->center_visible && state->center_surface != NULL) {
		set_dirty(state->center_surface);
	}
}

void center_invalidate_notification(struct mako_notification *notif) {
	struct mako_state *state = notif->state;
	if (state->center_visible && !notif->transient) {
		center_set_dirty(state);
	} else if (notif->surface != NULL) {
		set_dirty(notif->surface);
	}
}

bool center_shows_notification(struct mako_state *state,
		struct mako_notification *notif) {
	if (!state->center_visible || notif->transient) {
		return false;
	}
	if (!notif->in_history) {
		return true;
	}
	return state->config.center_show_history &&
		notif->close_reason == MAKO_NOTIFICATION_CLOSE_EXPIRED;
}

void center_set_visible(struct mako_state *state, bool visible) {
	if (state->center_visible == visible) {
		if (visible) {
			center_set_dirty(state);
		}
		return;
	}

	state->center_visible = visible;

	struct mako_notification *notif;
	wl_list_for_each(notif, &state->notifications, link) {
		clear_notification_hover(notif);
	}
	wl_list_for_each(notif, &state->history, link) {
		clear_notification_hover(notif);
	}

	if (visible) {
		center_ensure_backdrop(state);

		struct mako_surface *center_surface = center_get_surface(state, true);

		// Toast surfaces are replaced by the center; destroy them
		// immediately rather than waiting for a frame callback. Do this
		// before re-applying criteria so transient notifications get fresh
		// surfaces created above the backdrop and stay interactive.
		struct mako_surface *surf, *surf_tmp;
		wl_list_for_each_safe(surf, surf_tmp, &state->surfaces, link) {
			if (surf == state->center_surface ||
					surf == state->center_backdrop ||
					surf->center || surf->backdrop) {
				continue;
			}
			destroy_surface(surf);
		}

		wl_list_for_each(notif, &state->notifications, link) {
			if (apply_each_criteria(&state->config.criteria, notif,
					true) == -1) {
				fprintf(stderr, "Failed to apply criteria\n");
			}
			center_invalidate_notification(notif);
		}
		wl_list_for_each(notif, &state->history, link) {
			notif->surface = center_surface;
		}
	} else {
		// Closing the center expires the notifications that were shown in it
		// instead of turning them back into toasts. Expired notifications
		// remain available in the history/center when it is reopened.
		// Transient notifications were never part of the center, so leave
		// them active and put them back on regular toast surfaces.
		struct mako_notification *notif_tmp;
		wl_list_for_each_safe(notif, notif_tmp, &state->notifications, link) {
			if (!notif->transient) {
				close_notification(notif,
					MAKO_NOTIFICATION_CLOSE_EXPIRED, true);
			}
		}

		wl_list_for_each(notif, &state->notifications, link) {
			if (apply_each_criteria(&state->config.criteria, notif,
					true) == -1) {
				fprintf(stderr, "Failed to apply criteria\n");
			}
			center_invalidate_notification(notif);
		}

		wl_list_for_each(notif, &state->history, link) {
			notif->surface = NULL;
		}

		if (state->center_backdrop != NULL) {
			destroy_surface(state->center_backdrop);
			state->center_backdrop = NULL;
		}
		if (state->center_surface != NULL) {
			destroy_surface(state->center_surface);
		}
		schedule_trim_memory(state);
	}

	// Existing toast surfaces need to be torn down or brought back.
	struct mako_surface *surface;
	wl_list_for_each(surface, &state->surfaces, link) {
		set_dirty(surface);
	}

	emit_center_changed(state);
}

void center_scroll(struct mako_surface *surface, int amount) {
	int max_offset = surface->content_height - surface->height;
	if (max_offset < 0) {
		max_offset = 0;
	}
	int offset = surface->scroll_offset + amount;
	if (offset < 0) {
		offset = 0;
	} else if (offset > max_offset) {
		offset = max_offset;
	}
	if (offset == surface->scroll_offset) {
		return;
	}
	surface->scroll_offset = offset;
	set_dirty(surface);
}

void center_dismiss(struct mako_state *state) {
	close_all_notifications(state, MAKO_NOTIFICATION_CLOSE_DISMISSED, false);
	clear_history(state);
	// Match the center's Dismiss button, which also closes the center.
	center_set_visible(state, false);
}
