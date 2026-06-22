#define _POSIX_C_SOURCE 200809L

#include "wayclick_wl.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <limits.h>
#include <poll.h>
#include <unistd.h>

#include <wayland-client.h>
#include <wayland-client-protocol.h>
#include <wayland-cursor.h>

#include "viewporter-client.h"
#include "wlr-layer-shell-unstable-v1-client.h"
#include "wlr-virtual-pointer-unstable-v1-client.h"

/* wl_output desktop layout */

typedef struct {
    wayclick_output info;
    bool has_name, has_geometry, has_mode, has_scale, committed;
} OutputState;

typedef struct {
    OutputState **items;
    size_t count;
    size_t cap;
} OutputList;

static void output_list_add(OutputList *list, OutputState *st) {
    if (list->count == list->cap) {
        size_t cap = list->cap ? list->cap * 2 : 4;
        OutputState **items = realloc(list->items, cap * sizeof(OutputState *));
        if (!items) return;
        list->items = items;
        list->cap = cap;
    }
    list->items[list->count++] = st;
}

static void output_geometry(void *data, struct wl_output *wl_output,
        int32_t x, int32_t y, int32_t physical_width, int32_t physical_height,
        int32_t subpixel, const char *make, const char *model, int32_t transform) {
    (void)wl_output; (void)physical_width; (void)physical_height;
    (void)subpixel; (void)make; (void)model; (void)transform;
    OutputState *st = data;
    st->info.x = x;
    st->info.y = y;
    st->has_geometry = true;
}

static void output_mode(void *data, struct wl_output *wl_output,
        uint32_t flags, int32_t width, int32_t height, int32_t refresh) {
    (void)wl_output; (void)refresh;
    OutputState *st = data;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        st->info.width = width;
        st->info.height = height;
        st->has_mode = true;
    }
}

static void output_done(void *data, struct wl_output *wl_output) {
    (void)wl_output;
    OutputState *st = data;
    st->committed = true;
}

static void output_scale(void *data, struct wl_output *wl_output, int32_t scale) {
    (void)wl_output;
    OutputState *st = data;
    st->info.scale = scale;
    st->has_scale = true;
}

static void output_name(void *data, struct wl_output *wl_output, const char *name) {
    (void)wl_output;
    OutputState *st = data;
    snprintf(st->info.name, sizeof(st->info.name), "%s", name ? name : "");
    st->has_name = true;
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
};

static void desktop_finalize(wayclick_desktop *desk) {
    if (desk->count == 0) {
        desk->desktop_x = 0;
        desk->desktop_y = 0;
        desk->desktop_width = 1920;
        desk->desktop_height = 1080;
        return;
    }

    int32_t min_x = desk->outputs[0].x;
    int32_t min_y = desk->outputs[0].y;
    int32_t max_x = desk->outputs[0].x + desk->outputs[0].width;
    int32_t max_y = desk->outputs[0].y + desk->outputs[0].height;

    for (size_t i = 0; i < desk->count; i++) {
        wayclick_output *o = &desk->outputs[i];
        if (o->width <= 0 || o->height <= 0)
            continue;
        if (o->x < min_x) min_x = o->x;
        if (o->y < min_y) min_y = o->y;
        if (o->x + o->width > max_x) max_x = o->x + o->width;
        if (o->y + o->height > max_y) max_y = o->y + o->height;
    }

    desk->desktop_x = min_x;
    desk->desktop_y = min_y;
    desk->desktop_width = max_x - min_x;
    desk->desktop_height = max_y - min_y;
}

static void desktop_global(void *data, struct wl_registry *registry,
        uint32_t id, const char *interface, uint32_t version) {
    OutputList *list = data;
    if (strcmp(interface, wl_output_interface.name) != 0)
        return;
    uint32_t ver = version < 3 ? version : 3;
    struct wl_output *output = wl_registry_bind(registry, id, &wl_output_interface, ver);
    OutputState *st = calloc(1, sizeof(OutputState));
    if (!st)
        return;
    st->info.scale = 1;
    wl_output_add_listener(output, &output_listener, st);
    output_list_add(list, st);
}

static void desktop_global_remove(void *data, struct wl_registry *registry, uint32_t id) {
    (void)data;
    (void)registry;
    (void)id;
}

static const struct wl_registry_listener desktop_registry_listener = {
    .global = desktop_global,
    .global_remove = desktop_global_remove,
};

int wayclick_wl_query_desktop(wayclick_desktop *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));

    struct wl_display *display = wl_display_connect(NULL);
    if (!display) return -1;

    OutputList states = {0};
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &desktop_registry_listener, &states);
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);

    for (size_t i = 0; i < states.count; i++) {
        OutputState *st = states.items[i];
        if (!st->has_mode)
            continue;
        if (!st->has_scale)
            st->info.scale = 1;
        size_t n = out->count + 1;
        wayclick_output *outs = realloc(out->outputs, n * sizeof(wayclick_output));
        if (!outs) break;
        out->outputs = outs;
        out->outputs[out->count++] = st->info;
    }

    desktop_finalize(out);

    for (size_t i = 0; i < states.count; i++)
        free(states.items[i]);
    free(states.items);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return 0;
}

void wayclick_wl_free_desktop(wayclick_desktop *out) {
    if (!out) return;
    free(out->outputs);
    out->outputs = NULL;
    out->count = 0;
}

/* layer-shell cursor probe */

typedef struct {
    struct wl_display *display;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct zwlr_layer_shell_v1 *layer_shell;
    struct wp_viewporter *viewporter;
    struct zwlr_virtual_pointer_manager_v1 *vp_manager;
    struct wl_seat *seat;
    struct wl_pointer *pointer;
    struct zwlr_virtual_pointer_v1 *virtual_pointer;

    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer_surface;
    struct wp_viewport *viewport;
    struct wl_buffer *shm_buffer;
    int shm_fd;
    void *shm_data;

    bool running;
    bool configured;
    bool got_pos;
    bool nudged;
    int32_t cursor_x;
    int32_t cursor_y;
    int32_t output_x;
    int32_t output_y;
    int surface_w;
    int surface_h;
} CursorCtx;

static CursorCtx *g_cursor = NULL;

static void pointer_enter(void *data, struct wl_pointer *wl_pointer, uint32_t serial,
        struct wl_surface *surface, wl_fixed_t sx, wl_fixed_t sy) {
    (void)wl_pointer; (void)serial; (void)surface;
    CursorCtx *ctx = data;
    ctx->cursor_x = wl_fixed_to_int(sx) + ctx->output_x;
    ctx->cursor_y = wl_fixed_to_int(sy) + ctx->output_y;
    ctx->got_pos = true;
    ctx->running = false;
}

static void pointer_leave(void *data, struct wl_pointer *wl_pointer,
        uint32_t serial, struct wl_surface *surface) {
    (void)wl_pointer; (void)serial; (void)surface; (void)data;
}

static void pointer_motion(void *data, struct wl_pointer *wl_pointer,
        uint32_t time, wl_fixed_t sx, wl_fixed_t sy) {
    (void)wl_pointer; (void)time;
    CursorCtx *ctx = data;
    if (!ctx->got_pos) {
        ctx->cursor_x = wl_fixed_to_int(sx) + ctx->output_x;
        ctx->cursor_y = wl_fixed_to_int(sy) + ctx->output_y;
        ctx->got_pos = true;
        ctx->running = false;
    }
}

static void pointer_button(void *data, struct wl_pointer *wl_pointer,
        uint32_t serial, uint32_t time, uint32_t button, uint32_t state) {
    (void)wl_pointer; (void)serial; (void)time; (void)button; (void)state; (void)data;
}

static void pointer_axis(void *data, struct wl_pointer *wl_pointer,
        uint32_t time, uint32_t axis, wl_fixed_t value) {
    (void)wl_pointer; (void)time; (void)axis; (void)value; (void)data;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter,
    .leave = pointer_leave,
    .motion = pointer_motion,
    .button = pointer_button,
    .axis = pointer_axis,
};

static void ensure_pointer(CursorCtx *ctx) {
    if (!ctx->seat)
        return;
    if (!ctx->pointer) {
        ctx->pointer = wl_seat_get_pointer(ctx->seat);
        wl_pointer_add_listener(ctx->pointer, &pointer_listener, ctx);
    }
    if (ctx->vp_manager && !ctx->virtual_pointer) {
        ctx->virtual_pointer =
            zwlr_virtual_pointer_manager_v1_create_virtual_pointer(ctx->vp_manager, ctx->seat);
    }
}

static void seat_capabilities(void *data, struct wl_seat *wl_seat, uint32_t caps) {
    (void)wl_seat;
    CursorCtx *ctx = data;
    if (caps & WL_SEAT_CAPABILITY_POINTER)
        ensure_pointer(ctx);
}

static void seat_name(void *data, struct wl_seat *wl_seat, const char *name) {
    (void)data; (void)wl_seat; (void)name;
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities,
    .name = seat_name,
};

static void cursor_global(void *data, struct wl_registry *registry,
        uint32_t id, const char *interface, uint32_t version) {
    CursorCtx *ctx = data;
    if (strcmp(interface, wl_compositor_interface.name) == 0)
        ctx->compositor = wl_registry_bind(registry, id, &wl_compositor_interface, 4);
    else if (strcmp(interface, wl_shm_interface.name) == 0)
        ctx->shm = wl_registry_bind(registry, id, &wl_shm_interface, 1);
    else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0)
        ctx->layer_shell = wl_registry_bind(registry, id, &zwlr_layer_shell_v1_interface, 4);
    else if (strcmp(interface, wp_viewporter_interface.name) == 0)
        ctx->viewporter = wl_registry_bind(registry, id, &wp_viewporter_interface, 1);
    else if (strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name) == 0) {
        ctx->vp_manager = wl_registry_bind(registry, id, &zwlr_virtual_pointer_manager_v1_interface, 2);
        ensure_pointer(ctx);
    } else if (strcmp(interface, wl_seat_interface.name) == 0) {
        uint32_t ver = version < 1 ? version : 1;
        ctx->seat = wl_registry_bind(registry, id, &wl_seat_interface, ver);
        wl_seat_add_listener(ctx->seat, &seat_listener, ctx);
        ensure_pointer(ctx);
    }
}

static const struct wl_registry_listener cursor_registry_listener = {
    .global = cursor_global,
};

static int create_anonymous_fd(void) {
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    char path[256];
    if (runtime && snprintf(path, sizeof(path), "%s/wayclick-shm-XXXXXX", runtime) < (int)sizeof(path)) {
        int fd = mkstemp(path);
        if (fd >= 0) {
            unlink(path);
            return fd;
        }
    }
    char fallback[] = "/tmp/wayclick-shm-XXXXXX";
    int fd = mkstemp(fallback);
    if (fd >= 0)
        unlink(fallback);
    return fd;
}

static struct wl_buffer *create_shm_buffer(CursorCtx *ctx) {
    int fd = create_anonymous_fd();
    if (fd < 0)
        return NULL;

    if (ftruncate(fd, 4) < 0) {
        close(fd);
        return NULL;
    }

    void *data = mmap(NULL, 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        close(fd);
        return NULL;
    }
    memset(data, 0, 4);

    struct wl_shm_pool *pool = wl_shm_create_pool(ctx->shm, fd, 4);
    struct wl_buffer *buffer =
        wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);

    ctx->shm_fd = fd;
    ctx->shm_data = data;
    return buffer;
}

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *layer_surface,
        uint32_t serial, uint32_t width, uint32_t height) {
    CursorCtx *ctx = data;
    ctx->surface_w = (int)width;
    ctx->surface_h = (int)height;
    zwlr_layer_surface_v1_ack_configure(layer_surface, serial);

    wayclick_desktop desk = {0};
    if (wayclick_wl_query_desktop(&desk) == 0) {
        for (size_t i = 0; i < desk.count; i++) {
            wayclick_output *o = &desk.outputs[i];
            if (o->width == (int32_t)width && o->height == (int32_t)height) {
                ctx->output_x = o->x;
                ctx->output_y = o->y;
                break;
            }
        }
    }
    wayclick_wl_free_desktop(&desk);

    ensure_pointer(ctx);

    if (ctx->shm_buffer) {
        wl_buffer_destroy(ctx->shm_buffer);
        ctx->shm_buffer = NULL;
    }
    if (ctx->shm_data) {
        munmap(ctx->shm_data, 4);
        ctx->shm_data = NULL;
    }
    if (ctx->shm_fd >= 0) {
        close(ctx->shm_fd);
        ctx->shm_fd = -1;
    }

    struct wl_buffer *buffer = create_shm_buffer(ctx);
    if (!buffer)
        return;

    ctx->shm_buffer = buffer;
    wl_surface_attach(ctx->surface, buffer, 0, 0);
    wp_viewport_set_destination(ctx->viewport, width, height);
    wl_surface_damage(ctx->surface, 0, 0, INT32_MAX, INT32_MAX);
    wl_surface_commit(ctx->surface);
    ctx->configured = true;

    if (ctx->virtual_pointer) {
        zwlr_virtual_pointer_v1_motion(ctx->virtual_pointer, 0, 0, 0);
        zwlr_virtual_pointer_v1_frame(ctx->virtual_pointer);
    }
    wl_display_flush(ctx->display);
}

static void layer_closed(void *data, struct zwlr_layer_surface_v1 *layer_surface) {
    (void)data; (void)layer_surface;
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
    .configure = layer_configure,
    .closed = layer_closed,
};

static int uinput_nudge_once(void) {
    const char *path = access("/dev/uinput", W_OK) == 0 ? "/dev/uinput" : "/dev/input/uinput";
    int fd = open(path, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return -1;

    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(fd, UI_SET_EVBIT, EV_REL);
    ioctl(fd, UI_SET_RELBIT, REL_X);
    ioctl(fd, UI_SET_RELBIT, REL_Y);

    struct uinput_setup setup = {0};
    setup.id.bustype = BUS_USB;
    strncpy(setup.name, "wayclick-cursor-probe", sizeof(setup.name) - 1);
    if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        close(fd);
        return -1;
    }
    struct timespec delay = {.tv_sec = 0, .tv_nsec = 100000000};
    nanosleep(&delay, NULL);

    struct input_event ev = {0};
    ssize_t n;
    ev.type = EV_REL;
    ev.code = REL_X;
    ev.value = 1;
    n = write(fd, &ev, sizeof(ev));
    (void)n;
    ev.code = REL_Y;
    ev.value = 0;
    n = write(fd, &ev, sizeof(ev));
    (void)n;
    ev.type = EV_SYN;
    ev.code = SYN_REPORT;
    n = write(fd, &ev, sizeof(ev));
    (void)n;

    ioctl(fd, UI_DEV_DESTROY);
    close(fd);
    return 0;
}

static void cursor_cleanup(CursorCtx *ctx) {
    if (!ctx) return;
    if (ctx->viewport) wp_viewport_destroy(ctx->viewport);
    if (ctx->shm_buffer) wl_buffer_destroy(ctx->shm_buffer);
    if (ctx->shm_data) {
        munmap(ctx->shm_data, 4);
        ctx->shm_data = NULL;
    }
    if (ctx->shm_fd >= 0) {
        close(ctx->shm_fd);
        ctx->shm_fd = -1;
    }
    if (ctx->layer_surface) zwlr_layer_surface_v1_destroy(ctx->layer_surface);
    if (ctx->surface) wl_surface_destroy(ctx->surface);
    if (ctx->pointer) wl_pointer_destroy(ctx->pointer);
    if (ctx->virtual_pointer) zwlr_virtual_pointer_v1_destroy(ctx->virtual_pointer);
    if (ctx->seat) wl_seat_destroy(ctx->seat);
    if (ctx->display) wl_display_disconnect(ctx->display);
    free(ctx);
}

static int cursor_begin(CursorCtx **out_ctx) {
    CursorCtx *ctx = calloc(1, sizeof(CursorCtx));
    if (!ctx) return -1;
    ctx->running = true;
    ctx->shm_fd = -1;

    ctx->display = wl_display_connect(NULL);
    if (!ctx->display) {
        free(ctx);
        return -1;
    }

    struct wl_registry *registry = wl_display_get_registry(ctx->display);
    wl_registry_add_listener(registry, &cursor_registry_listener, ctx);
    wl_display_roundtrip(ctx->display);
    wl_display_dispatch(ctx->display);
    ensure_pointer(ctx);

    if (!ctx->layer_shell || !ctx->compositor || !ctx->viewporter || !ctx->shm) {
        cursor_cleanup(ctx);
        return -1;
    }

    ctx->surface = wl_compositor_create_surface(ctx->compositor);
    ctx->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        ctx->layer_shell, ctx->surface, NULL,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "wayclick-cursor");
  zwlr_layer_surface_v1_add_listener(ctx->layer_surface, &layer_listener, ctx);
    ctx->viewport = wp_viewporter_get_viewport(ctx->viewporter, ctx->surface);
    zwlr_layer_surface_v1_set_anchor(ctx->layer_surface,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_keyboard_interactivity(ctx->layer_surface, false);
    zwlr_layer_surface_v1_set_exclusive_zone(ctx->layer_surface, -1);
    wl_surface_commit(ctx->surface);
    wl_display_flush(ctx->display);

    *out_ctx = ctx;
    return 0;
}

static int cursor_dispatch(CursorCtx *ctx, int timeout_ms) {
    if (!ctx) return -1;
    while (ctx->running) {
        while (wl_display_prepare_read(ctx->display) != 0) {
            if (wl_display_dispatch_pending(ctx->display) < 0)
                return -1;
        }
        struct pollfd pfd = {.fd = wl_display_get_fd(ctx->display), .events = POLLIN};
        int ret = poll(&pfd, 1, timeout_ms);
        if (ret > 0) {
            wl_display_read_events(ctx->display);
            wl_display_dispatch_pending(ctx->display);
        } else {
            wl_display_cancel_read(ctx->display);
            if (ret == 0)
                break;
            return -1;
        }
        if (ctx->got_pos)
            break;
        if (ctx->configured && !ctx->nudged) {
            uinput_nudge_once();
            ctx->nudged = true;
        }
    }
    return 0;
}

int wayclick_wl_query_cursor(int32_t *x, int32_t *y) {
    if (!x || !y) return -1;
    wayclick_wl_query_cursor_cancel();

    CursorCtx *ctx = NULL;
    if (cursor_begin(&ctx) != 0)
        return -1;
    g_cursor = ctx;

    cursor_dispatch(ctx, 1500);
    if (!ctx->got_pos && ctx->configured && !ctx->nudged) {
        uinput_nudge_once();
        ctx->nudged = true;
        ctx->running = true;
        cursor_dispatch(ctx, 1500);
    }

    if (ctx->got_pos) {
        *x = ctx->cursor_x;
        *y = ctx->cursor_y;
        wayclick_wl_query_cursor_cancel();
        return 0;
    }
    wayclick_wl_query_cursor_cancel();
    return -1;
}

int wayclick_wl_query_cursor_resume(int32_t *x, int32_t *y, int timeout_ms) {
    if (!g_cursor || !x || !y) return -1;
    if (!g_cursor->nudged) {
        uinput_nudge_once();
        g_cursor->nudged = true;
    }
    g_cursor->running = true;
    cursor_dispatch(g_cursor, timeout_ms);
    if (g_cursor->got_pos) {
        *x = g_cursor->cursor_x;
        *y = g_cursor->cursor_y;
        wayclick_wl_query_cursor_cancel();
        return 0;
    }
    return -1;
}

void wayclick_wl_query_cursor_cancel(void) {
    if (!g_cursor) return;
    CursorCtx *ctx = g_cursor;
    g_cursor = NULL;
    cursor_cleanup(ctx);
}

/* layer-shell click-to-pick */

#define PICK_MAX_OUTPUTS 16
#define WL_KEY_ESC 9

typedef struct PickSurface {
    struct PickCtx *ctx;
    struct wl_output *output;
    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    struct wl_buffer *buffer;
    int shm_fd;
    void *shm_data;
    int32_t output_x, output_y;
    int w, h;
    bool configured;
} PickSurface;

typedef struct PickCtx {
    struct wl_display *display;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct zwlr_layer_shell_v1 *layer_shell;
    struct wp_viewporter *viewporter;
    struct wl_seat *seat;
    struct wl_pointer *pointer;
    struct wl_keyboard *keyboard;

    struct wl_cursor_theme *cursor_theme;
    struct wl_cursor *cursor;
    struct wl_surface *cursor_surface;

    PickSurface surfaces[PICK_MAX_OUTPUTS];
    size_t output_count;
    size_t configured_count;

    PickSurface *active;
    bool running;
    bool got_pick;
    bool cancelled;
    int32_t pick_x;
    int32_t pick_y;
    int32_t shm_fd;
    void *shm_data;
} PickCtx;

static PickCtx *g_pick = NULL;

static void pick_set_crosshair(PickCtx *ctx, uint32_t serial) {
    if (!ctx->pointer || !ctx->cursor || ctx->cursor->image_count == 0)
        return;
    struct wl_cursor_image *image = ctx->cursor->images[0];
    if (!ctx->cursor_surface)
        ctx->cursor_surface = wl_compositor_create_surface(ctx->compositor);
    wl_surface_attach(ctx->cursor_surface, wl_cursor_image_get_buffer(image), 0, 0);
    wl_surface_damage_buffer(ctx->cursor_surface, 0, 0, image->width, image->height);
    wl_surface_commit(ctx->cursor_surface);
    wl_pointer_set_cursor(ctx->pointer, serial, ctx->cursor_surface,
        image->hotspot_x, image->hotspot_y);
}

static void pick_update_pos(PickCtx *ctx, PickSurface *ps, wl_fixed_t sx, wl_fixed_t sy) {
    ctx->active = ps;
    ctx->pick_x = wl_fixed_to_int(sx) + ps->output_x;
    ctx->pick_y = wl_fixed_to_int(sy) + ps->output_y;
}

static void pick_pointer_enter(void *data, struct wl_pointer *wl_pointer, uint32_t serial,
        struct wl_surface *surface, wl_fixed_t sx, wl_fixed_t sy) {
    (void)wl_pointer;
    PickCtx *ctx = data;
    for (size_t i = 0; i < ctx->output_count; i++) {
        if (ctx->surfaces[i].surface == surface) {
            pick_update_pos(ctx, &ctx->surfaces[i], sx, sy);
            pick_set_crosshair(ctx, serial);
            return;
        }
    }
}

static void pick_pointer_motion(void *data, struct wl_pointer *wl_pointer,
        uint32_t time, wl_fixed_t sx, wl_fixed_t sy) {
    (void)wl_pointer;
    (void)time;
    PickCtx *ctx = data;
    if (ctx->active)
        pick_update_pos(ctx, ctx->active, sx, sy);
}

static void pick_pointer_button(void *data, struct wl_pointer *wl_pointer,
        uint32_t serial, uint32_t time, uint32_t button, uint32_t state) {
    (void)wl_pointer;
    (void)serial;
    (void)time;
    PickCtx *ctx = data;
    if (button == BTN_LEFT && state == WL_POINTER_BUTTON_STATE_PRESSED) {
        ctx->got_pick = true;
        ctx->running = false;
    }
}

static void pick_pointer_leave(void *data, struct wl_pointer *wl_pointer,
        uint32_t serial, struct wl_surface *surface) {
    (void)data;
    (void)wl_pointer;
    (void)serial;
    (void)surface;
}

static void pick_pointer_axis(void *data, struct wl_pointer *wl_pointer,
        uint32_t time, uint32_t axis, wl_fixed_t value) {
    (void)data;
    (void)wl_pointer;
    (void)time;
    (void)axis;
    (void)value;
}

static const struct wl_pointer_listener pick_pointer_listener = {
    .enter = pick_pointer_enter,
    .leave = pick_pointer_leave,
    .motion = pick_pointer_motion,
    .button = pick_pointer_button,
    .axis = pick_pointer_axis,
};

static void pick_keyboard_keymap(void *data, struct wl_keyboard *wl_keyboard,
        uint32_t format, int32_t fd, uint32_t size) {
    (void)data;
    (void)wl_keyboard;
    (void)format;
    (void)size;
    if (fd >= 0)
        close(fd);
}

static void pick_keyboard_key(void *data, struct wl_keyboard *wl_keyboard, uint32_t serial,
        uint32_t time, uint32_t key, uint32_t state) {
    (void)wl_keyboard;
    (void)serial;
    (void)time;
    PickCtx *ctx = data;
    if (state == WL_KEYBOARD_KEY_STATE_PRESSED && key == WL_KEY_ESC) {
        ctx->cancelled = true;
        ctx->running = false;
    }
}

static void pick_keyboard_modifiers(void *data, struct wl_keyboard *wl_keyboard,
        uint32_t serial, uint32_t mods_depressed, uint32_t mods_latched,
        uint32_t mods_locked, uint32_t group) {
    (void)data;
    (void)wl_keyboard;
    (void)serial;
    (void)mods_depressed;
    (void)mods_latched;
    (void)mods_locked;
    (void)group;
}

static void pick_keyboard_enter(void *data, struct wl_keyboard *wl_keyboard, uint32_t serial,
        struct wl_surface *surface, struct wl_array *keys) {
    (void)data;
    (void)wl_keyboard;
    (void)serial;
    (void)surface;
    (void)keys;
}

static void pick_keyboard_leave(void *data, struct wl_keyboard *wl_keyboard, uint32_t serial,
        struct wl_surface *surface) {
    (void)data;
    (void)wl_keyboard;
    (void)serial;
    (void)surface;
}

static void pick_keyboard_repeat_info(void *data, struct wl_keyboard *wl_keyboard,
        int32_t rate, int32_t delay) {
    (void)data;
    (void)wl_keyboard;
    (void)rate;
    (void)delay;
}

static const struct wl_keyboard_listener pick_keyboard_listener = {
    .keymap = pick_keyboard_keymap,
    .enter = pick_keyboard_enter,
    .leave = pick_keyboard_leave,
    .key = pick_keyboard_key,
    .modifiers = pick_keyboard_modifiers,
    .repeat_info = pick_keyboard_repeat_info,
};

static void pick_ensure_input(PickCtx *ctx) {
    if (!ctx->seat)
        return;
    if (!ctx->pointer) {
        ctx->pointer = wl_seat_get_pointer(ctx->seat);
        wl_pointer_add_listener(ctx->pointer, &pick_pointer_listener, ctx);
    }
    if (!ctx->keyboard) {
        ctx->keyboard = wl_seat_get_keyboard(ctx->seat);
        wl_keyboard_add_listener(ctx->keyboard, &pick_keyboard_listener, ctx);
    }
}

static void pick_seat_capabilities(void *data, struct wl_seat *wl_seat, uint32_t caps) {
    (void)wl_seat;
    PickCtx *ctx = data;
    if (caps & WL_SEAT_CAPABILITY_POINTER)
        pick_ensure_input(ctx);
    if (caps & WL_SEAT_CAPABILITY_KEYBOARD)
        pick_ensure_input(ctx);
}

static void pick_seat_name(void *data, struct wl_seat *wl_seat, const char *name) {
    (void)data;
    (void)wl_seat;
    (void)name;
}

static const struct wl_seat_listener pick_seat_listener = {
    .capabilities = pick_seat_capabilities,
    .name = pick_seat_name,
};

typedef struct {
    struct wl_output *output;
    int32_t x, y, width, height;
    bool has_geometry, has_mode, ready;
} PickOutputInfo;

static void pick_output_geometry(void *data, struct wl_output *wl_output,
        int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t subpixel,
        const char *make, const char *model, int32_t transform) {
    (void)wl_output;
    (void)pw;
    (void)ph;
    (void)subpixel;
    (void)make;
    (void)model;
    (void)transform;
    PickOutputInfo *info = data;
    info->x = x;
    info->y = y;
    info->has_geometry = true;
}

static void pick_output_mode(void *data, struct wl_output *wl_output,
        uint32_t flags, int32_t width, int32_t height, int32_t refresh) {
    (void)wl_output;
    (void)refresh;
    PickOutputInfo *info = data;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        info->width = width;
        info->height = height;
        info->has_mode = true;
    }
}

static void pick_output_done(void *data, struct wl_output *wl_output) {
    (void)wl_output;
    PickOutputInfo *info = data;
    info->ready = true;
}

static void pick_output_scale(void *data, struct wl_output *wl_output, int32_t scale) {
    (void)wl_output;
    (void)scale;
    (void)data;
}

static void pick_output_name(void *data, struct wl_output *wl_output, const char *name) {
    (void)wl_output;
    (void)name;
    (void)data;
}

static const struct wl_output_listener pick_output_listener = {
    .geometry = pick_output_geometry,
    .mode = pick_output_mode,
    .done = pick_output_done,
    .scale = pick_output_scale,
    .name = pick_output_name,
};

static void pick_global(void *data, struct wl_registry *registry,
        uint32_t id, const char *interface, uint32_t version) {
    PickCtx *ctx = data;
    if (strcmp(interface, wl_compositor_interface.name) == 0)
        ctx->compositor = wl_registry_bind(registry, id, &wl_compositor_interface, 4);
    else if (strcmp(interface, wl_shm_interface.name) == 0)
        ctx->shm = wl_registry_bind(registry, id, &wl_shm_interface, 1);
    else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0)
        ctx->layer_shell = wl_registry_bind(registry, id, &zwlr_layer_shell_v1_interface, 4);
    else if (strcmp(interface, wp_viewporter_interface.name) == 0)
        ctx->viewporter = wl_registry_bind(registry, id, &wp_viewporter_interface, 1);
    else if (strcmp(interface, wl_seat_interface.name) == 0) {
        uint32_t ver = version < 1 ? version : 1;
        ctx->seat = wl_registry_bind(registry, id, &wl_seat_interface, ver);
        wl_seat_add_listener(ctx->seat, &pick_seat_listener, ctx);
        pick_ensure_input(ctx);
    } else if (strcmp(interface, wl_output_interface.name) == 0 &&
            ctx->output_count < PICK_MAX_OUTPUTS) {
        uint32_t ver = version < 3 ? version : 3;
        struct wl_output *output = wl_registry_bind(registry, id, &wl_output_interface, ver);
        PickOutputInfo *info = calloc(1, sizeof(PickOutputInfo));
        if (!info)
            return;
        info->output = output;
        wl_output_add_listener(output, &pick_output_listener, info);
        PickSurface *ps = &ctx->surfaces[ctx->output_count++];
        ps->ctx = ctx;
        ps->output = output;
        wl_proxy_set_user_data((struct wl_proxy *)output, info);
    }
}

static const struct wl_registry_listener pick_registry_listener = {
    .global = pick_global,
};

static struct wl_buffer *pick_create_overlay_buffer(PickCtx *ctx, PickSurface *ps) {
    int fd = create_anonymous_fd();
    if (fd < 0)
        return NULL;
    if (ftruncate(fd, 4) < 0) {
        close(fd);
        return NULL;
    }
    void *data = mmap(NULL, 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        close(fd);
        return NULL;
    }
    uint32_t *pixel = data;
    *pixel = 0x40000000;

    struct wl_shm_pool *pool = wl_shm_create_pool(ctx->shm, fd, 4);
    struct wl_buffer *buffer =
        wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    ps->shm_fd = fd;
    ps->shm_data = data;
    return buffer;
}

static void pick_layer_configure(void *data, struct zwlr_layer_surface_v1 *layer_surface,
        uint32_t serial, uint32_t width, uint32_t height) {
    PickSurface *ps = data;
    PickCtx *ctx = ps->ctx;
    ps->w = (int)width;
    ps->h = (int)height;
    zwlr_layer_surface_v1_ack_configure(layer_surface, serial);

    PickOutputInfo *info = wl_proxy_get_user_data((struct wl_proxy *)ps->output);
    if (info && info->has_geometry) {
        ps->output_x = info->x;
        ps->output_y = info->y;
    }

    pick_ensure_input(ctx);

    if (ps->buffer)
        wl_buffer_destroy(ps->buffer);
    if (ps->shm_data) {
        munmap(ps->shm_data, 4);
        ps->shm_data = NULL;
    }
    if (ps->shm_fd >= 0) {
        close(ps->shm_fd);
        ps->shm_fd = -1;
    }

    ps->buffer = pick_create_overlay_buffer(ctx, ps);
    if (!ps->buffer)
        return;

    wl_surface_attach(ps->surface, ps->buffer, 0, 0);
    wp_viewport_set_destination(ps->viewport, width, height);
    wl_surface_damage(ps->surface, 0, 0, INT32_MAX, INT32_MAX);
    wl_surface_commit(ps->surface);
    ps->configured = true;
    ctx->configured_count++;
    wl_display_flush(ctx->display);
}

static void pick_layer_closed(void *data, struct zwlr_layer_surface_v1 *layer_surface) {
    (void)data;
    (void)layer_surface;
}

static const struct zwlr_layer_surface_v1_listener pick_layer_listener = {
    .configure = pick_layer_configure,
    .closed = pick_layer_closed,
};

static void pick_surface_destroy(PickSurface *ps) {
    if (!ps)
        return;
    if (ps->viewport)
        wp_viewport_destroy(ps->viewport);
    if (ps->buffer)
        wl_buffer_destroy(ps->buffer);
    if (ps->shm_data) {
        munmap(ps->shm_data, 4);
        ps->shm_data = NULL;
    }
    if (ps->shm_fd >= 0) {
        close(ps->shm_fd);
        ps->shm_fd = -1;
    }
    if (ps->layer)
        zwlr_layer_surface_v1_destroy(ps->layer);
    if (ps->surface)
        wl_surface_destroy(ps->surface);
    if (ps->output) {
        PickOutputInfo *info = wl_proxy_get_user_data((struct wl_proxy *)ps->output);
        free(info);
        wl_output_destroy(ps->output);
        ps->output = NULL;
    }
    memset(ps, 0, sizeof(*ps));
}

static void pick_cleanup(PickCtx *ctx) {
    if (!ctx)
        return;
    for (size_t i = 0; i < ctx->output_count; i++)
        pick_surface_destroy(&ctx->surfaces[i]);
    if (ctx->cursor_surface)
        wl_surface_destroy(ctx->cursor_surface);
    if (ctx->cursor_theme)
        wl_cursor_theme_destroy(ctx->cursor_theme);
    if (ctx->pointer)
        wl_pointer_destroy(ctx->pointer);
    if (ctx->keyboard)
        wl_keyboard_destroy(ctx->keyboard);
    if (ctx->seat)
        wl_seat_destroy(ctx->seat);
    if (ctx->display)
        wl_display_disconnect(ctx->display);
    free(ctx);
}

static int pick_dispatch_once(PickCtx *ctx, int timeout_ms) {
    if (!ctx || !ctx->running)
        return 0;
    while (wl_display_prepare_read(ctx->display) != 0) {
        if (wl_display_dispatch_pending(ctx->display) < 0)
            return -1;
    }
    struct pollfd pfd = {.fd = wl_display_get_fd(ctx->display), .events = POLLIN};
    int ret = poll(&pfd, 1, timeout_ms);
    if (ret > 0) {
        wl_display_read_events(ctx->display);
        wl_display_dispatch_pending(ctx->display);
    } else {
        wl_display_cancel_read(ctx->display);
        if (ret < 0)
            return -1;
    }
    return 0;
}

struct wayclick_pick {
    PickCtx *ctx;
    int phase;
    int64_t deadline_ms;
};

static PickCtx *pick_ctx_create(int timeout_ms) {
    wayclick_wl_pick_position_cancel();

    PickCtx *ctx = calloc(1, sizeof(PickCtx));
    if (!ctx)
        return NULL;
    ctx->running = true;
    for (size_t i = 0; i < PICK_MAX_OUTPUTS; i++)
        ctx->surfaces[i].shm_fd = -1;
    g_pick = ctx;

    ctx->display = wl_display_connect(NULL);
    if (!ctx->display) {
        pick_cleanup(ctx);
        g_pick = NULL;
        return NULL;
    }

    struct wl_registry *registry = wl_display_get_registry(ctx->display);
    wl_registry_add_listener(registry, &pick_registry_listener, ctx);
    wl_display_roundtrip(ctx->display);
    wl_display_roundtrip(ctx->display);
    pick_ensure_input(ctx);

    if (!ctx->layer_shell || !ctx->compositor || !ctx->viewporter || !ctx->shm ||
            ctx->output_count == 0) {
        pick_cleanup(ctx);
        g_pick = NULL;
        return NULL;
    }

    ctx->cursor_theme = wl_cursor_theme_load(NULL, 24, ctx->shm);
    if (ctx->cursor_theme) {
        ctx->cursor = wl_cursor_theme_get_cursor(ctx->cursor_theme, "crosshair");
        if (!ctx->cursor)
            ctx->cursor = wl_cursor_theme_get_cursor(ctx->cursor_theme, "cross");
    }

    for (size_t i = 0; i < ctx->output_count; i++) {
        PickSurface *ps = &ctx->surfaces[i];
        ps->shm_fd = -1;
        ps->surface = wl_compositor_create_surface(ctx->compositor);
        ps->layer = zwlr_layer_shell_v1_get_layer_surface(
            ctx->layer_shell, ps->surface, ps->output,
            ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "wayclick-pick");
        zwlr_layer_surface_v1_add_listener(ps->layer, &pick_layer_listener, ps);
        ps->viewport = wp_viewporter_get_viewport(ctx->viewporter, ps->surface);
        zwlr_layer_surface_v1_set_anchor(ps->layer,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
        zwlr_layer_surface_v1_set_keyboard_interactivity(ps->layer, i == 0);
        zwlr_layer_surface_v1_set_exclusive_zone(ps->layer, -1);
        wl_surface_commit(ps->surface);
    }
    wl_display_flush(ctx->display);
    (void)timeout_ms;
    return ctx;
}

wayclick_pick *wayclick_wl_pick_begin(int timeout_ms) {
    struct timespec ts;
    PickCtx *ctx = pick_ctx_create(timeout_ms);
    if (!ctx)
        return NULL;

    wayclick_pick *pick = calloc(1, sizeof(wayclick_pick));
    if (!pick) {
        pick_cleanup(ctx);
        g_pick = NULL;
        return NULL;
    }
    pick->ctx = ctx;
    pick->phase = 0;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        pick->deadline_ms = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    else
        pick->deadline_ms = 0;
    pick->deadline_ms += timeout_ms > 0 ? timeout_ms : 120000;
    return pick;
}

int wayclick_wl_pick_step(wayclick_pick *pick) {
    if (!pick || !pick->ctx)
        return -1;

    struct timespec ts;
    int64_t now = 0;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        now = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    if (pick->deadline_ms > 0 && now >= pick->deadline_ms)
        return -1;

    PickCtx *ctx = pick->ctx;
    if (pick_dispatch_once(ctx, 0) < 0)
        return -1;

    if (pick->phase == 0) {
        if (ctx->configured_count == 0 && pick->deadline_ms > 0 && now >= pick->deadline_ms - 1000)
            return -1;
        if (ctx->configured_count < ctx->output_count)
            return 0;
        if (ctx->configured_count == 0)
            return -1;
        pick->phase = 1;
        ctx->running = true;
    }

    if (ctx->got_pick)
        return 1;
    if (ctx->cancelled)
        return -2;
    return 0;
}

void wayclick_wl_pick_get_result(wayclick_pick *pick, int32_t *x, int32_t *y) {
    if (!pick || !pick->ctx)
        return;
    if (x) *x = pick->ctx->pick_x;
    if (y) *y = pick->ctx->pick_y;
}

void wayclick_wl_pick_end(wayclick_pick *pick) {
    if (!pick)
        return;
    if (pick->ctx) {
        pick_cleanup(pick->ctx);
        g_pick = NULL;
    }
    free(pick);
}

int wayclick_wl_pick_position(int32_t *x, int32_t *y, int timeout_ms) {
    if (!x || !y)
        return -1;

    wayclick_pick *pick = wayclick_wl_pick_begin(timeout_ms);
    if (!pick)
        return -1;

    int wait_ms = timeout_ms > 0 ? timeout_ms : 120000;
    while (wait_ms > 0) {
        int rc = wayclick_wl_pick_step(pick);
        if (rc != 0) {
            int out = rc;
            if (rc == 1) {
                wayclick_wl_pick_get_result(pick, x, y);
                out = 0;
            }
            wayclick_wl_pick_end(pick);
            return out;
        }
        wait_ms -= 16;
        struct timespec delay = {.tv_sec = 0, .tv_nsec = 16000000};
        nanosleep(&delay, NULL);
    }

    wayclick_wl_pick_end(pick);
    return -1;
}

void wayclick_wl_pick_position_cancel(void) {
    if (!g_pick)
        return;
    PickCtx *ctx = g_pick;
    g_pick = NULL;
    pick_cleanup(ctx);
}
