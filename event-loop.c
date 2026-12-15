#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/timerfd.h>
#include <signal.h>
#include <sys/signalfd.h>
#include <time.h>
#include <unistd.h>

#include "event-loop.h"

static int init_signalfd() {
	sigset_t mask;
	int sfd;

	sigemptyset(&mask);
	sigaddset(&mask, SIGINT);
	sigaddset(&mask, SIGTERM);
	sigaddset(&mask, SIGQUIT);

	if (sigprocmask(SIG_BLOCK, &mask, NULL) == -1) {
		fprintf(stderr, "sigprocmask: %s", strerror(errno));
		return -1;
	}

	if ((sfd = signalfd(-1, &mask, SFD_NONBLOCK)) == -1) {
		fprintf(stderr, "signalfd: %s", strerror(errno));
		return -1;
	}

	return sfd;
}

bool init_event_loop(struct mako_event_loop *loop, sd_bus *bus,
		struct wl_display *display) {
	if ((loop->sfd = init_signalfd()) == -1) {
		return false;
	}

	loop->fds[MAKO_EVENT_SIGNAL] = (struct pollfd){
		.fd = loop->sfd,
		.events = POLLIN,
	};

	loop->fds[MAKO_EVENT_DBUS] = (struct pollfd){
		.fd = sd_bus_get_fd(bus),
		.events = POLLIN,
	};

	loop->fds[MAKO_EVENT_WAYLAND] = (struct pollfd){
		.fd = wl_display_get_fd(display),
		.events = POLLIN,
	};

	loop->fds[MAKO_EVENT_TIMER] = (struct pollfd){
		.fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC),
		.events = POLLIN,
	};
	if (loop->fds[MAKO_EVENT_TIMER].fd == -1) {
		fprintf(stderr, "timerfd_create: %s\n", strerror(errno));
		close(loop->sfd);
		return false;
	}

	loop->bus = bus;
	loop->display = display;
	loop->timer_batch_depth = 0;
	wl_list_init(&loop->timers);

	return true;
}

void finish_event_loop(struct mako_event_loop *loop) {
	close(loop->fds[MAKO_EVENT_TIMER].fd);
	loop->fds[MAKO_EVENT_TIMER].fd = -1;

	struct mako_timer *timer, *tmp;
	wl_list_for_each_safe(timer, tmp, &loop->timers, link) {
		destroy_timer(timer);
	}
}

static void timespec_add(struct timespec *t, int delta_ms) {
	static const long ms = 1000000, s = 1000000000;

	int delta_ms_low = delta_ms % 1000;
	int delta_s_high = delta_ms / 1000;

	t->tv_sec += delta_s_high;

	t->tv_nsec += (long)delta_ms_low * ms;
	if (t->tv_nsec >= s) {
		t->tv_nsec -= s;
		++t->tv_sec;
	}
}

static bool timespec_less(struct timespec *t1, struct timespec *t2) {
	if (t1->tv_sec != t2->tv_sec) {
		return t1->tv_sec < t2->tv_sec;
	}
	return t1->tv_nsec < t2->tv_nsec;
}

void update_event_loop_timers(struct mako_event_loop *loop) {
	int timer_fd = loop->fds[MAKO_EVENT_TIMER].fd;
	if (timer_fd < 0) {
		return;
	}

	struct mako_timer *timer, *next = NULL;
	wl_list_for_each(timer, &loop->timers, link) {
		if (next == NULL || timespec_less(&timer->at, &next->at)) {
			next = timer;
		}
	}
	loop->next_timer = next;

	struct itimerspec delay = {0};
	if (next != NULL) {
		delay.it_value = next->at;
	}
	errno = 0;
	if (timerfd_settime(timer_fd, TFD_TIMER_ABSTIME, &delay, NULL) < 0) {
		fprintf(stderr, "failed to timerfd_settime(): %s\n",
			strerror(errno));
	}
}

struct mako_timer *add_event_loop_timer(struct mako_event_loop *loop,
		int delay_ms, mako_event_loop_timer_func_t func, void *data) {
	struct mako_timer *timer = calloc(1, sizeof(struct mako_timer));
	if (timer == NULL) {
		fprintf(stderr, "allocation failed\n");
		return NULL;
	}
	timer->event_loop = loop;
	timer->func = func;
	timer->user_data = data;
	wl_list_insert(&loop->timers, &timer->link);

	clock_gettime(CLOCK_MONOTONIC, &timer->at);
	timespec_add(&timer->at, delay_ms);

	if (loop->timer_batch_depth == 0) {
		update_event_loop_timers(loop);
	}
	return timer;
}

int64_t timer_remaining_ms(struct mako_timer *timer) {
	if (timer == NULL) {
		return 0;
	}

	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);

	int64_t remaining =
		(int64_t)(timer->at.tv_sec - now.tv_sec) * 1000 +
		(timer->at.tv_nsec - now.tv_nsec) / 1000000;
	return remaining > 0 ? remaining : 0;
}

void reschedule_timer(struct mako_timer *timer, int delay_ms) {
	if (timer == NULL) {
		return;
	}

	clock_gettime(CLOCK_MONOTONIC, &timer->at);
	timespec_add(&timer->at, delay_ms);
	if (timer->event_loop->timer_batch_depth == 0) {
		update_event_loop_timers(timer->event_loop);
	}
}

void destroy_timer(struct mako_timer *timer) {
	if (timer == NULL) {
		return;
	}
	struct mako_event_loop *loop = timer->event_loop;

	if (loop->next_timer == timer) {
		loop->next_timer = NULL;
	}

	wl_list_remove(&timer->link);
	free(timer);

	if (loop->timer_batch_depth == 0) {
		update_event_loop_timers(loop);
	}
}

void begin_event_loop_timer_batch(struct mako_event_loop *loop) {
	++loop->timer_batch_depth;
}

void end_event_loop_timer_batch(struct mako_event_loop *loop) {
	if (loop->timer_batch_depth == 0) {
		return;
	}
	--loop->timer_batch_depth;
	if (loop->timer_batch_depth == 0) {
		update_event_loop_timers(loop);
	}
}

static void handle_event_loop_timer(struct mako_event_loop *loop) {
	int timer_fd = loop->fds[MAKO_EVENT_TIMER].fd;
	uint64_t expirations;
	ssize_t n = read(timer_fd, &expirations, sizeof(expirations));
	if (n < 0) {
		fprintf(stderr, "failed to read from timer FD\n");
		return;
	}

	struct mako_timer *timer = loop->next_timer;
	if (timer == NULL) {
		return;
	}

	mako_event_loop_timer_func_t func = timer->func;
	void *user_data = timer->user_data;
	destroy_timer(timer);

	func(user_data);
}

int run_event_loop(struct mako_event_loop *loop) {
	loop->running = true;

	int ret = 0;

	// Unprocessed messages can be queued up by synchronous sd_bus methods. We
	// need to process these.
	do {
		ret = sd_bus_process(loop->bus, NULL);
	} while (ret > 0);

	if (ret < 0) {
		return ret;
	}

	while (loop->running) {
		errno = 0;

		// Wayland requests can be generated while handling non-Wayland events.
		// We need to flush these.
		do {
			ret = wl_display_dispatch_pending(loop->display);
		} while (ret > 0);

		if (ret < 0) {
			fprintf(stderr, "failed to dispatch pending Wayland events\n");
			break;
		}

		// If the socket is full, wait for POLLOUT instead of silently
		// stalling until unrelated inbound traffic arrives.
		int wayland_ret = wl_display_flush(loop->display);
		bool wayland_pending = wayland_ret < 0 && errno == EAGAIN;
		if (wayland_ret < 0 && !wayland_pending) {
			fprintf(stderr, "failed to flush Wayland events: %s\n",
				strerror(errno));
			ret = -1;
			break;
		}
		loop->fds[MAKO_EVENT_WAYLAND].events =
			POLLIN | (wayland_pending ? POLLOUT : 0);

		// Same for D-Bus. Ask sd-bus which events it needs so a full
		// outgoing queue is retried via POLLOUT.
		ret = sd_bus_flush(loop->bus);
		if (ret < 0 && ret != -EAGAIN) {
			fprintf(stderr, "failed to flush D-Bus: %s\n",
				strerror(-ret));
			break;
		}
		int dbus_events = sd_bus_get_events(loop->bus);
		if (dbus_events < 0) {
			fprintf(stderr, "failed to get D-Bus events: %s\n",
				strerror(-dbus_events));
			ret = dbus_events;
			break;
		}
		loop->fds[MAKO_EVENT_DBUS].events =
			(short)(dbus_events | POLLIN);

		ret = poll(loop->fds, MAKO_EVENT_COUNT, -1);
		if (!loop->running) {
			ret = 0;
			break;
		}
		if (ret < 0) {
			fprintf(stderr, "failed to poll(): %s\n", strerror(errno));
			break;
		}

		for (size_t i = 0; i < MAKO_EVENT_COUNT; ++i) {
			if (loop->fds[i].revents & POLLHUP) {
				loop->running = false;
				break;
			}
			if (loop->fds[i].revents & POLLERR) {
				fprintf(stderr, "failed to poll() socket %zu\n", i);
				ret = -1;
				break;
			}
		}
		if (!loop->running || ret < 0) {
			break;
		}

		if (loop->fds[MAKO_EVENT_SIGNAL].revents & POLLIN) {
			break;
		}

		if (loop->fds[MAKO_EVENT_DBUS].revents & POLLIN) {
			do {
				ret = sd_bus_process(loop->bus, NULL);
			} while (ret > 0);

			if (ret < 0) {
				fprintf(stderr, "failed to process D-Bus: %s\n",
					strerror(-ret));
				break;
			}
		}
		if (loop->fds[MAKO_EVENT_DBUS].revents & POLLOUT) {
			int flush_ret = sd_bus_flush(loop->bus);
			if (flush_ret < 0 && flush_ret != -EAGAIN) {
				fprintf(stderr, "failed to flush D-Bus: %s\n",
					strerror(-flush_ret));
				ret = flush_ret;
				break;
			}
		}

		if (loop->fds[MAKO_EVENT_WAYLAND].revents & POLLIN) {
			ret = wl_display_dispatch(loop->display);
			if (ret < 0) {
				fprintf(stderr, "failed to read Wayland events\n");
				break;
			}
		}
		if (loop->fds[MAKO_EVENT_WAYLAND].revents & POLLOUT) {
			if (wl_display_flush(loop->display) < 0 && errno != EAGAIN) {
				fprintf(stderr, "failed to flush Wayland events: %s\n",
					strerror(errno));
				ret = -1;
				break;
			}
		}

		if (loop->fds[MAKO_EVENT_TIMER].revents & POLLIN) {
			handle_event_loop_timer(loop);
		}
	}
	return ret;
}
