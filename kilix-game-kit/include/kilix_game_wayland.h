#ifndef KILIX_GAME_WAYLAND_H
#define KILIX_GAME_WAYLAND_H

/* Optional startup sizing for native clients. Include only in the Wayland
 * backend. An xdg_toplevel configure of 0 by 0 lets the client choose, but
 * does not imply that the game's preferred size will fit this display. */
#include <stdbool.h>
#include <stdint.h>
#include <wayland-client.h>

typedef struct kilix_game_output {
    struct wl_output *object;
    int32_t width, height, scale, transform;
    uint32_t name;
} kilix_game_output;

typedef struct kilix_game_outputs {
    kilix_game_output screens[8];
    int32_t bound_width, bound_height;
    bool finished;
} kilix_game_outputs;

static inline void kilix_game_output_geometry(
    void *data, struct wl_output *output, int32_t x, int32_t y,
    int32_t width, int32_t height, int32_t subpixel, const char *make,
    const char *model, int32_t transform)
{
    (void)output; (void)x; (void)y; (void)width; (void)height;
    (void)subpixel; (void)make; (void)model;
    ((kilix_game_output *)data)->transform = transform;
}

static inline void kilix_game_output_mode(void *data, struct wl_output *output,
                                          uint32_t flags, int32_t width,
                                          int32_t height, int32_t refresh)
{
    kilix_game_output *o = (kilix_game_output *)data;
    (void)output; (void)refresh;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        o->width = width;
        o->height = height;
    }
}

static inline void kilix_game_output_done(void *data, struct wl_output *output)
{
    (void)data; (void)output;
}

static inline void kilix_game_output_scale(void *data, struct wl_output *output,
                                           int32_t factor)
{
    (void)output;
    ((kilix_game_output *)data)->scale = factor;
}

/* Call from registry.global for wl_output. Only v2 events are needed. */
static inline void kilix_game_output_bind(kilix_game_outputs *outputs,
                                           struct wl_registry *registry,
                                           uint32_t name, uint32_t version)
{
    static const struct wl_output_listener listener = {
        .geometry = kilix_game_output_geometry,
        .mode = kilix_game_output_mode,
        .done = kilix_game_output_done,
        .scale = kilix_game_output_scale
    };
    if (outputs->finished || version == 0) return;
    for (size_t i = 0; i < sizeof outputs->screens / sizeof *outputs->screens; ++i) {
        kilix_game_output *o = &outputs->screens[i];
        if (o->object) continue;
        o->name = name;
        o->object = (struct wl_output *)wl_registry_bind(
            registry, name, &wl_output_interface, version < 2 ? version : 2);
        if (o->object) wl_output_add_listener(o->object, &listener, o);
        break;
    }
}

static inline void kilix_game_output_remove(kilix_game_outputs *outputs, uint32_t name)
{
    for (size_t i = 0; i < sizeof outputs->screens / sizeof *outputs->screens; ++i) {
        kilix_game_output *o = &outputs->screens[i];
        if (o->object && o->name == name) {
            wl_output_destroy(o->object);
            *o = (kilix_game_output){0};
        }
    }
}

static inline void kilix_game_outputs_finish(kilix_game_outputs *outputs)
{
    outputs->finished = true;
    for (size_t i = 0; i < sizeof outputs->screens / sizeof *outputs->screens; ++i) {
        kilix_game_output *o = &outputs->screens[i];
        if (o->object) wl_output_destroy(o->object);
        o->object = NULL;
    }
}

/* Only for the first client-selected size. Prefer compositor bounds, then
 * the smallest logical display. Leave space for a panel and decorations.
 * Keep the original aspect ratio wherever the minimum size permits it. */
static inline void kilix_game_initial_size(const kilix_game_outputs *outputs,
                                            int min_w, int min_h, int *width, int *height)
{
    int w = *width, h = *height;
    int limit_w = outputs->bound_width, limit_h = outputs->bound_height;
    if (w <= 0 || h <= 0) return;
    if (limit_w <= 0 || limit_h <= 0) {
        limit_w = limit_h = 0;
        for (size_t i = 0; i < sizeof outputs->screens / sizeof *outputs->screens; ++i) {
            const kilix_game_output *o = &outputs->screens[i];
            int scale = o->scale > 0 ? o->scale : 1;
            bool swap = (o->transform & 1) != 0;
            int x = (swap ? o->height : o->width) / scale;
            int y = (swap ? o->width : o->height) / scale;
            if (x <= 0 || y <= 0) continue;
            if (!limit_w || x < limit_w) limit_w = x;
            if (!limit_h || y < limit_h) limit_h = y;
        }
        if (!limit_w || !limit_h) {
            limit_w = 1024;
            limit_h = 680;
        }
        limit_w -= limit_w / 12;
        limit_h -= limit_h / 8;
    }
    if (w > limit_w) {
        h = (int)((int64_t)h * limit_w / w);
        w = limit_w;
    }
    if (h > limit_h) {
        w = (int)((int64_t)w * limit_h / h);
        h = limit_h;
    }
    *width = w < min_w ? min_w : w;
    *height = h < min_h ? min_h : h;
}

#endif
