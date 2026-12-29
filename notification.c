#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <pango/pangocairo.h>
#include <wayland-client.h>
#include <linux/input-event-codes.h>

#include "center.h"
#include "config.h"
#include "criteria.h"
#include "dbus.h"
#include "event-loop.h"
#include "mako.h"
#include "notification.h"
#include "icon.h"
#include "surface.h"
#include "string-util.h"
#include "wayland.h"

bool hotspot_at(struct mako_hotspot *hotspot, int32_t x, int32_t y) {
	return x >= hotspot->x &&
		y >= hotspot->y &&
		x < hotspot->x + hotspot->width &&
		y < hotspot->y + hotspot->height;
}

void clear_notification_hover(struct mako_notification *notif) {
	struct mako_seat *seat;
	wl_list_for_each(seat, &notif->state->seats, link) {
		if (seat->pointer.hovered_notification == notif) {
			seat->pointer.hovered_notification = NULL;
			resume_notification_timer(notif);
		}
		if (seat->pointer.hovered_action != NULL &&
				seat->pointer.hovered_action->notification == notif) {
			seat->pointer.hovered_action->hover = false;
			seat->pointer.hovered_action = NULL;
		}
	}
}

void pause_notification_timer(struct mako_notification *notif) {
	if (notif->timer == NULL || notif->timer_paused) {
		return;
	}

	int64_t remaining = timer_remaining_ms(notif->timer);
	if (remaining > INT32_MAX) {
		remaining = INT32_MAX;
	}
	notif->remaining_timeout = (int32_t)remaining;
	notif->timer_paused = true;
	// Keep the timer alive but push it far into the future while hovered.
	reschedule_timer(notif->timer, INT32_MAX);
}

void resume_notification_timer(struct mako_notification *notif) {
	if (notif->timer == NULL || !notif->timer_paused) {
		return;
	}

	// A notification hovered after its timeout elapsed still has to expire,
	// so use the smallest possible delay instead of leaving it parked.
	int delay = notif->remaining_timeout > 0 ? notif->remaining_timeout : 1;
	reschedule_timer(notif->timer, delay);
	notif->timer_paused = false;
	notif->remaining_timeout = 0;
}

// Releases everything a notification owns, without re-allocating defaults.
static void clear_notification_data(struct mako_notification *notif) {
	struct mako_action *action, *tmp;
	wl_list_for_each_safe(action, tmp, &notif->actions, link) {
		wl_list_remove(&action->link);
		free(action->key);
		free(action->title);
		free(action);
	}

	destroy_timer(notif->timer);
	notif->timer = NULL;

	destroy_icon(notif->icon);
	notif->icon = NULL;

	free(notif->app_name);
	free(notif->app_icon);
	free(notif->summary);
	free(notif->body);
	free(notif->category);
	free(notif->desktop_entry);
	free(notif->tag);
	notif->app_name = NULL;
	notif->app_icon = NULL;
	notif->summary = NULL;
	notif->body = NULL;
	notif->category = NULL;
	notif->desktop_entry = NULL;
	notif->tag = NULL;

	if (notif->image_data != NULL) {
		free(notif->image_data->data);
		free(notif->image_data);
		notif->image_data = NULL;
	}
}

void reset_notification(struct mako_notification *notif) {
	clear_notification_data(notif);

	notif->urgency = MAKO_NOTIFICATION_URGENCY_UNKNOWN;
	notif->progress = -1;
	notif->close_reason = MAKO_NOTIFICATION_CLOSE_UNKNOWN;
	notif->in_history = false;
	notif->transient = false;
	notif->timer_paused = false;
	notif->remaining_timeout = 0;
	notif->row_height_valid = false;

	notif->app_name = strdup("");
	notif->app_icon = strdup("");
	notif->summary = strdup("");
	notif->body = strdup("");
	notif->category = strdup("");
	notif->desktop_entry = strdup("");
	notif->tag = strdup("");
}

struct mako_notification *create_notification(struct mako_state *state) {
	struct mako_notification *notif =
		calloc(1, sizeof(struct mako_notification));
	if (notif == NULL) {
		fprintf(stderr, "allocation failed\n");
		return NULL;
	}

	notif->state = state;
	++state->last_id;
	notif->id = state->last_id;
	wl_list_init(&notif->actions);
	wl_list_init(&notif->link);
	reset_notification(notif);

	// Start ungrouped.
	notif->group_index = -1;

	return notif;
}

void destroy_notification(struct mako_notification *notif) {
	clear_notification_hover(notif);

	wl_list_remove(&notif->link);

	clear_notification_data(notif);

	finish_style(&notif->style);
	free(notif);
}

static void maybe_close_empty_center(struct mako_state *state, bool dismissed) {
	if (!dismissed || !state->config.center_close_on_empty ||
			!state->center_visible ||
			!wl_list_empty(&state->notifications)) {
		return;
	}
	center_set_visible(state, false);
}

static void remove_history_notification_internal(struct mako_state *state,
		struct mako_notification *notif);

static void close_notification_internal(struct mako_notification *notif,
		enum mako_notification_close_reason reason,
		bool add_to_history, bool emit_events) {
	struct mako_state *state = notif->state;

	if (notif->in_history) {
		// Archived notifications have already been reported as closed. Remove
		// them from history without re-archiving or re-notifying.
		remove_history_notification_internal(state, notif);
		if (emit_events) {
			center_set_dirty(state);
			emit_notifications_changed(state);
		}
		return;
	}

	bool dismissed = reason == MAKO_NOTIFICATION_CLOSE_DISMISSED ||
		reason == MAKO_NOTIFICATION_CLOSE_REQUEST;
	if (dismissed || notif->transient) {
		// Dismissed notifications are never archived, whether they were
		// dismissed directly or through an action button. Transient
		// notifications are never shown in the center, so they must never
		// be added to its history either.
		add_to_history = false;
	} else if (reason == MAKO_NOTIFICATION_CLOSE_EXPIRED &&
			!state->config.center_show_history) {
		// Expired notifications are only retained while they can be shown in
		// the center. Otherwise they are no longer part of the center.
		add_to_history = false;
	}

	clear_notification_hover(notif);
	notify_notification_closed(notif, reason);
	notif->close_reason = reason;
	wl_list_remove(&notif->link);  // Remove so regrouping works...
	wl_list_init(&notif->link);  // ...but destroy will remove again.

	struct mako_criteria *notif_criteria = create_criteria_from_notification(
			notif, &notif->style.group_criteria_spec);
	if (notif_criteria) {
		group_notifications(state, notif_criteria);
		destroy_criteria(notif_criteria);
	}

	// Once the last active notification is dismissed, the center is empty.
	// Don't keep any expired notifications around in that case.
	bool clear_archived = dismissed && wl_list_empty(&state->notifications);

	if (!notif->style.history ||
		state->config.max_history <= 0) {
		center_invalidate_notification(notif);
		destroy_notification(notif);
		if (clear_archived) {
			clear_history(state);
		}
		schedule_trim_memory(state);
		if (emit_events) {
			emit_notifications_changed(state);
		}
		maybe_close_empty_center(state, dismissed);
		return;
	}

	destroy_timer(notif->timer);
	notif->timer = NULL;

	if (add_to_history) {
		// Invalidate while the toast/center surface is still referenced.
		center_invalidate_notification(notif);
		notif->surface = NULL;
		notif->in_history = true;
		wl_list_insert(&state->history, &notif->link);
		while (wl_list_length(&state->history) > state->config.max_history) {
			struct mako_notification *n =
				wl_container_of(state->history.prev, n, link);
			center_set_dirty(state);
			destroy_notification(n);
		}
	} else {
		center_invalidate_notification(notif);
		destroy_notification(notif);
	}

	if (clear_archived) {
		clear_history(state);
	}

	schedule_trim_memory(state);
	if (emit_events) {
		emit_notifications_changed(state);
	}
	maybe_close_empty_center(state, dismissed);
}

void close_notification(struct mako_notification *notif,
		enum mako_notification_close_reason reason,
		bool add_to_history) {
	close_notification_internal(notif, reason, add_to_history, true);
}

static void remove_history_notification_internal(struct mako_state *state,
		struct mako_notification *notif) {
	if (!notif->in_history) {
		return;
	}

	clear_notification_hover(notif);
	wl_list_remove(&notif->link);
	wl_list_init(&notif->link);
	notif->in_history = false;
	destroy_notification(notif);
}

void remove_history_notification(struct mako_state *state,
		struct mako_notification *notif) {
	if (!notif->in_history) {
		return;
	}

	remove_history_notification_internal(state, notif);

	center_set_dirty(state);
	emit_notifications_changed(state);
	schedule_trim_memory(state);
}

void clear_history(struct mako_state *state) {
	if (wl_list_empty(&state->history)) {
		return;
	}

	struct mako_notification *notif, *tmp;
	wl_list_for_each_safe(notif, tmp, &state->history, link) {
		remove_history_notification_internal(state, notif);
	}

	center_set_dirty(state);
	emit_notifications_changed(state);
	schedule_trim_memory(state);
}

struct mako_notification *get_notification(struct mako_state *state,
		uint32_t id) {
	struct mako_notification *notif;
	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->id == id) {
			return notif;
		}
	}
	return NULL;
}

struct mako_notification *get_tagged_notification(struct mako_state *state,
		const char *tag, const char *app_name) {
	struct mako_notification *notif;
	wl_list_for_each(notif, &state->notifications, link) {
		if (notif->tag && strlen(notif->tag) != 0 &&
				strcmp(notif->tag, tag) == 0 &&
				strcmp(notif->app_name, app_name) == 0) {
			return notif;
		}
	}
	wl_list_for_each(notif, &state->history, link) {
		if (notif->tag && strlen(notif->tag) != 0 &&
				strcmp(notif->tag, tag) == 0 &&
				strcmp(notif->app_name, app_name) == 0) {
			return notif;
		}
	}
	return NULL;
}

void close_group_notifications(struct mako_notification *top_notif,
		enum mako_notification_close_reason reason,
		bool add_to_history) {
	struct mako_state *state = top_notif->state;

	if (top_notif->style.group_criteria_spec.none) {
		// No grouping, just close the notification
		close_notification(top_notif, reason, add_to_history);
		return;
	}

	struct mako_criteria *notif_criteria = create_criteria_from_notification(
		top_notif, &top_notif->style.group_criteria_spec);

	struct mako_notification *notif, *tmp;
	wl_list_for_each_safe(notif, tmp, &state->notifications, link) {
		if (match_criteria(notif_criteria, notif)) {
			close_notification(notif, reason, add_to_history);
		}
	}

	destroy_criteria(notif_criteria);
}

void close_all_notifications(struct mako_state *state,
		enum mako_notification_close_reason reason,
		bool add_to_history) {
	struct mako_notification *notif, *tmp;
	wl_list_for_each_safe(notif, tmp, &state->notifications, link) {
		close_notification_internal(notif, reason, add_to_history, false);
	}
	schedule_trim_memory(state);
	emit_notifications_changed(state);
}

static size_t trim_space(char *dst, const char *src) {
	size_t src_len = strlen(src);
	const char *start = src;
	const char *end = src + src_len;

	while (start != end && isspace(start[0])) {
		++start;
	}

	while (end != start && isspace(end[-1])) {
		--end;
	}

	size_t trimmed_len = end - start;
	memmove(dst, start, trimmed_len);
	dst[trimmed_len] = '\0';
	return trimmed_len;
}

static const char *escape_markup_char(char c) {
	switch (c) {
	case '&': return "&amp;";
	case '<': return "&lt;";
	case '>': return "&gt;";
	case '\'': return "&apos;";
	case '"': return "&quot;";
	}
	return NULL;
}

static size_t escape_markup(const char *s, char *buf) {
	size_t len = 0;
	while (s[0] != '\0') {
		const char *replacement = escape_markup_char(s[0]);
		if (replacement != NULL) {
			size_t replacement_len = strlen(replacement);
			if (buf != NULL) {
				memcpy(buf + len, replacement, replacement_len);
			}
			len += replacement_len;
		} else {
			if (buf != NULL) {
				buf[len] = s[0];
			}
			++len;
		}
		++s;
	}
	if (buf != NULL) {
		buf[len] = '\0';
	}
	return len;
}

// Any new format specifiers must also be added to VALID_FORMAT_SPECIFIERS.

char *format_hidden_text(char variable, bool *markup, void *data) {
	struct mako_hidden_format_data *format_data = data;
	switch (variable) {
	case 'h':
		return mako_asprintf("%zu", format_data->hidden);
	case 't':
		return mako_asprintf("%zu", format_data->count);
	}
	return NULL;
}

char *format_notif_text(char variable, bool *markup, void *data) {
	struct mako_notification *notif = data;
	switch (variable) {
	case 'a':
		return strdup(notif->app_name);
	case 'i':
		return mako_asprintf("%d", notif->id);
	case 's':
		return strdup(notif->summary);
	case 'b':
		*markup = notif->style.markup;
		return strdup(notif->body);
	case 'g':
		return mako_asprintf("%d", notif->group_count);
	}
	return NULL;
}

static bool append_text(char **buf, size_t *cap, size_t *len,
		const char *text, size_t text_len) {
	if (*len + text_len + 1 > *cap) {
		size_t new_cap = *cap > 0 ? *cap : 128;
		while (new_cap < *len + text_len + 1) {
			new_cap *= 2;
		}
		char *new_buf = realloc(*buf, new_cap);
		if (new_buf == NULL) {
			return false;
		}
		*buf = new_buf;
		*cap = new_cap;
	}

	if (text != NULL && text_len > 0) {
		memcpy(*buf + *len, text, text_len);
	}
	*len += text_len;
	(*buf)[*len] = '\0';
	return true;
}

// Formats `format` into a newly allocated buffer, escaping values that are not
// valid markup.
char *format_text_alloc(const char *format, mako_format_func_t format_func,
		void *data) {
	size_t cap = 0, len = 0;
	char *buf = NULL;

	const char *last = format;
	while (1) {
		const char *current = strchr(last, '%');
		size_t chunk_len = current != NULL && current[1] != '\0' ?
			(size_t)(current - last) : strlen(last);

		if (!append_text(&buf, &cap, &len, last, chunk_len)) {
			free(buf);
			return NULL;
		}

		if (current == NULL || current[1] == '\0') {
			break;
		}

		char *value = NULL;
		bool markup = false;

		if (current[1] == '%') {
			value = strdup("%");
		} else {
			value = format_func(current[1], &markup, data);
		}
		if (value == NULL) {
			value = strdup("");
		}
		if (value == NULL) {
			free(buf);
			return NULL;
		}

		bool escape = !markup ||
			!pango_parse_markup(value, -1, 0, NULL, NULL, NULL, NULL);
		if (escape) {
			size_t value_len = escape_markup(value, NULL);
			if (!append_text(&buf, &cap, &len, NULL, value_len)) {
				free(value);
				free(buf);
				return NULL;
			}
			escape_markup(value, buf + len - value_len);
		} else {
			size_t value_len = strlen(value);
			if (!append_text(&buf, &cap, &len, value, value_len)) {
				free(value);
				free(buf);
				return NULL;
			}
		}
		free(value);

		last = current + 2;
	}

	if (buf == NULL) {
		buf = strdup("");
	}
	if (buf != NULL) {
		trim_space(buf, buf);
	}
	return buf;
}

static const struct mako_binding *get_button_binding(struct mako_style *style,
		uint32_t button) {
	switch (button) {
	case BTN_LEFT:
		return &style->button_bindings.left;
	case BTN_RIGHT:
		return &style->button_bindings.right;
	case BTN_MIDDLE:
		return &style->button_bindings.middle;
	}
	return NULL;
}

static void try_invoke_action(struct mako_notification *notif,
		const char *target_action,
		const struct mako_binding_context *ctx) {
	struct mako_action *action;
	wl_list_for_each(action, &notif->actions, link) {
		if (strcmp(action->key, target_action) == 0) {
			char *activation_token = NULL;
			if (ctx != NULL) {
				activation_token = create_xdg_activation_token(
					ctx->surface, ctx->seat, ctx->serial);
			}
			notify_action_invoked(action, activation_token);
			free(activation_token);
			break;
		}
	}
	close_notification(notif, MAKO_NOTIFICATION_CLOSE_DISMISSED, false);
}

void notification_execute_binding(struct mako_notification *notif,
		const struct mako_binding *binding,
		const struct mako_binding_context *ctx) {
	switch (binding->action) {
	case MAKO_BINDING_NONE:
		break;
	case MAKO_BINDING_DISMISS:
		close_notification(notif, MAKO_NOTIFICATION_CLOSE_DISMISSED, false);
		break;
	case MAKO_BINDING_DISMISS_NO_HISTORY:
		close_notification(notif, MAKO_NOTIFICATION_CLOSE_DISMISSED, false);
		break;
	case MAKO_BINDING_DISMISS_GROUP:
		close_group_notifications(notif, MAKO_NOTIFICATION_CLOSE_DISMISSED, false);
		break;
	case MAKO_BINDING_DISMISS_ALL:
		close_all_notifications(notif->state, MAKO_NOTIFICATION_CLOSE_DISMISSED, false);
		break;
	case MAKO_BINDING_INVOKE_ACTION:
		assert(binding->action_name != NULL);
		try_invoke_action(notif, binding->action_name, ctx);
		break;
	case MAKO_BINDING_EXEC:
		assert(binding->command != NULL);
		pid_t pid = fork();
		if (pid < 0) {
			perror("fork failed");
			break;
		} else if (pid == 0) {
			// Double-fork to avoid SIGCHLD issues
			pid = fork();
			if (pid < 0) {
				perror("fork failed");
				_exit(1);
			} else if (pid == 0) {
				// We pass variables using additional sh arguments. To convert
				// back the arguments to variables, insert a short script
				// preamble before the user's command.
				const char setup_vars[] = "id=\"$1\"\n";

				char *cmd = mako_asprintf("%s%s", setup_vars, binding->command);

				char id_str[32];
				snprintf(id_str, sizeof(id_str), "%" PRIu32, notif->id);

				char *const argv[] = { "sh", "-c", cmd, "sh", id_str, NULL };
				execvp("sh", argv);
				perror("exec failed");
				_exit(1);
			}
			_exit(0);
		}
		if (waitpid(pid, NULL, 0) < 0) {
			perror("waitpid failed");
		}
		break;
	}
}

static bool try_invoke_action_at(struct mako_notification *notif, int32_t x,
		int32_t y, const struct mako_binding_context *ctx) {
	if (!notif->style.action_buttons || !notif->style.actions) {
		return false;
	}

	struct mako_action *action;
	wl_list_for_each(action, &notif->actions, link) {
		if (action->hotspot.width <= 0 || action->hotspot.height <= 0) {
			continue;
		}
		if (hotspot_at(&action->hotspot, x, y)) {
			try_invoke_action(notif, action->key, ctx);
			return true;
		}
	}

	return false;
}

void notification_handle_button(struct mako_notification *notif, uint32_t button,
		enum wl_pointer_button_state state, int32_t x, int32_t y,
		const struct mako_binding_context *ctx) {
	if (state != WL_POINTER_BUTTON_STATE_RELEASED) {
		return;
	}

	// Left clicks on a rendered action button invoke that specific action;
	// other buttons keep their configured bindings.
	if (button == BTN_LEFT && try_invoke_action_at(notif, x, y, ctx)) {
		return;
	}

	const struct mako_binding *binding =
		get_button_binding(&notif->style, button);
	if (binding != NULL) {
		notification_execute_binding(notif, binding, ctx);
	}
}

void notification_handle_touch(struct mako_notification *notif, int32_t x,
		int32_t y, const struct mako_binding_context *ctx) {
	if (try_invoke_action_at(notif, x, y, ctx)) {
		return;
	}
	notification_execute_binding(notif, &notif->style.touch_binding, ctx);
}

/*
 * Searches through the notifications list and returns the next position at
 * which to insert. If no results for the specified urgency are found,
 * it will return the closest link searching in the direction specified.
 * (-1 for lower, 1 or upper).
 */
static struct wl_list *get_last_notif_by_urgency(struct wl_list *notifications,
		enum mako_notification_urgency urgency, int direction) {
	enum mako_notification_urgency current = urgency;

	if (wl_list_empty(notifications)) {
		return notifications;
	}

	while (current <= MAKO_NOTIFICATION_URGENCY_CRITICAL &&
			current >= MAKO_NOTIFICATION_URGENCY_UNKNOWN) {
		struct mako_notification *notif;
		wl_list_for_each_reverse(notif, notifications, link) {
			if (notif->urgency == current) {
				return &notif->link;
			}
		}
		current += direction;
	}

	return notifications;
}

void insert_notification(struct mako_state *state, struct mako_notification *notif) {
	struct mako_config *config = &state->config;
	struct wl_list *insert_node;

	if (config->sort_criteria == MAKO_SORT_CRITERIA_TIME &&
			!(config->sort_asc & MAKO_SORT_CRITERIA_TIME)) {
		insert_node = &state->notifications;
	} else if (config->sort_criteria == MAKO_SORT_CRITERIA_TIME &&
			(config->sort_asc & MAKO_SORT_CRITERIA_TIME)) {
		insert_node = state->notifications.prev;
	} else if (config->sort_criteria & MAKO_SORT_CRITERIA_URGENCY) {
		int direction = (config->sort_asc & MAKO_SORT_CRITERIA_URGENCY) ? -1 : 1;
		int offset = 0;
		if (!(config->sort_asc & MAKO_SORT_CRITERIA_TIME)) {
			offset = direction;
		}
		insert_node = get_last_notif_by_urgency(&state->notifications,
			notif->urgency + offset, direction);
	} else {
		insert_node = &state->notifications;
	}

	wl_list_insert(insert_node, &notif->link);

	emit_notifications_changed(state);
}

// Iterate through all of the current notifications and group any that share
// the same values for all of the criteria fields in `spec`. Returns the number
// of notifications in the resulting group, or -1 if something goes wrong
// with criteria.
int group_notifications(struct mako_state *state, struct mako_criteria *criteria) {
	struct wl_list matches = {0};
	wl_list_init(&matches);

	// Now we're going to find all of the matching notifications and stick
	// them in a different list. Removing the first one from the global list
	// is technically unnecessary, since it will go back in the same place, but
	// it makes the rest of this logic nicer.
	struct wl_list *location = NULL;  // The place we're going to reinsert them.
	struct mako_notification *notif = NULL, *tmp = NULL;
	size_t count = 0;
	wl_list_for_each_safe(notif, tmp, &state->notifications, link) {
		if (!match_criteria(criteria, notif)) {
			continue;
		}

		if (!location) {
			location = notif->link.prev;
		}

		wl_list_remove(&notif->link);
		wl_list_insert(matches.prev, &notif->link);
		notif->group_index = count++;
	}

	// If count is zero, we don't need to worry about changing anything. The
	// notification's style has its grouping criteria set to none.

	if (count == 1) {
		// If we matched a single notification, it means that it has grouping
		// criteria set, but didn't have any others to group with. This makes
		// it ungrouped just as if it had no grouping criteria. If this is a
		// new notification, its index is already set to -1. However, this also
		// happens when a notification had been part of a group and all the
		// others have closed, so we need to set it anyway.
		// We can't use the current pointer, wl_list_for_each_safe clobbers it.
		notif = wl_container_of(matches.prev, notif, link);
		notif->group_index = -1;
	}

	// Now we need to rematch criteria for all of the grouped notifications,
	// in case it changes their styles. We also take this opportunity to record
	// the total number of notifications in the group, so that it can be used
	// in the notifications' format.
	// We can't skip this even if there was only a single match, as we may be
	// removing the second-to-last notification of a group, and still need to
	// potentially change style now that the matched one isn't in a group
	// anymore.
	wl_list_for_each(notif, &matches, link) {
		notif->group_count = count;
	}

	// Place all of the matches back into the list where the first one was
	// originally.
	wl_list_insert_list(location, &matches);

	// We don't actually re-apply criteria here, that will happen just before
	// we render each notification anyway.

	return count;
}
