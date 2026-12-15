#ifndef MAKO_SURFACE_H
#define MAKO_SURFACE_H

#include "config.h"

struct mako_state;
struct mako_surface;

void destroy_surface(struct mako_surface *surface);
struct mako_surface *create_surface(struct mako_state *state, const char *output,
		enum zwlr_layer_shell_v1_layer layer, uint32_t anchor);

// Return freed heap pages to the OS where the allocator supports it.
void trim_memory(void);
// Defer trim_memory() so bursts of closes only trim once.
void schedule_trim_memory(struct mako_state *state);
#endif
