#ifndef MAKO_CENTER_H
#define MAKO_CENTER_H

#include <stdbool.h>

struct mako_state;
struct mako_surface;
struct mako_notification;

bool center_is_visible(struct mako_state *state);
void center_set_visible(struct mako_state *state, bool visible);
void center_ensure_backdrop(struct mako_state *state);
struct mako_surface *center_get_surface(struct mako_state *state, bool create);
void center_set_dirty(struct mako_state *state);
void center_invalidate_notification(struct mako_notification *notif);
bool center_shows_notification(struct mako_state *state,
	struct mako_notification *notif);
void center_scroll(struct mako_surface *surface, int amount);
void center_dismiss(struct mako_state *state);

#endif
