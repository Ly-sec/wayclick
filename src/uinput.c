#include "uinput.h"

#include "log.h"
#include "wl/wayclick_wl.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

struct WcUinput {
    int fd;
    int screen_w;
    int screen_h;
    bool has_abs;
};

static int g_screen_w = 0;
static int g_screen_h = 0;

int wc_uinput_screen_width(void) { return g_screen_w; }
int wc_uinput_screen_height(void) { return g_screen_h; }

static void ensure_screen_size(void) {
    if (g_screen_w > 0 && g_screen_h > 0)
        return;
    wayclick_desktop desk = {0};
    if (wayclick_wl_query_desktop(&desk) == 0 && desk.desktop_width > 0) {
        g_screen_w = desk.desktop_width;
        g_screen_h = desk.desktop_height;
    } else {
        g_screen_w = 1920;
        g_screen_h = 1080;
    }
    wayclick_wl_free_desktop(&desk);
}

static void emit(int fd, uint16_t type, uint16_t code, int32_t value) {
    struct input_event ev = {0};
    ev.type = type;
    ev.code = code;
    ev.value = value;
    ssize_t n = write(fd, &ev, sizeof(ev));
    (void)n;
}

static void sync(int fd) {
    emit(fd, EV_SYN, SYN_REPORT, 0);
}

static uint16_t btn_code(WcMouseButton btn) {
    switch (btn) {
    case WC_BTN_LEFT: return BTN_LEFT;
    case WC_BTN_RIGHT: return BTN_RIGHT;
    case WC_BTN_MIDDLE: return BTN_MIDDLE;
    }
    return BTN_LEFT;
}

WcUinput *wc_uinput_open(bool absolute) {
    ensure_screen_size();

    const char *path = access("/dev/uinput", W_OK) == 0 ? "/dev/uinput" : "/dev/input/uinput";
    int fd = open(path, O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        fprintf(stderr, "wayclick: cannot open %s (%s)\n", path, strerror(errno));
        fprintf(stderr, "Add your user to the 'input' group.\n");
        return NULL;
    }

    ioctl(fd, UI_SET_EVBIT, EV_KEY);
    ioctl(fd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(fd, UI_SET_KEYBIT, BTN_RIGHT);
    ioctl(fd, UI_SET_KEYBIT, BTN_MIDDLE);
    ioctl(fd, UI_SET_EVBIT, EV_REL);
    ioctl(fd, UI_SET_RELBIT, REL_X);
    ioctl(fd, UI_SET_RELBIT, REL_Y);

    bool has_abs = false;
    if (absolute) {
        ioctl(fd, UI_SET_EVBIT, EV_ABS);
        ioctl(fd, UI_SET_ABSBIT, ABS_X);
        ioctl(fd, UI_SET_ABSBIT, ABS_Y);
        has_abs = true;
    }

    struct uinput_setup setup = {0};
    setup.id.bustype = BUS_USB;
    setup.id.vendor = 0x5678;
    setup.id.product = 0x1234;
    strncpy(setup.name, "wayclick-virtual-mouse", sizeof(setup.name) - 1);

    if (ioctl(fd, UI_DEV_SETUP, &setup) < 0 || ioctl(fd, UI_DEV_CREATE) < 0) {
        fprintf(stderr, "wayclick: uinput setup failed: %s\n", strerror(errno));
        close(fd);
        return NULL;
    }

    if (has_abs) {
        struct uinput_abs_setup ax = {.code = ABS_X};
        ax.absinfo.minimum = 0;
        ax.absinfo.maximum = g_screen_w - 1;
        ax.absinfo.resolution = 1;
        ioctl(fd, UI_ABS_SETUP, &ax);
        struct uinput_abs_setup ay = {.code = ABS_Y};
        ay.absinfo.minimum = 0;
        ay.absinfo.maximum = g_screen_h - 1;
        ay.absinfo.resolution = 1;
        ioctl(fd, UI_ABS_SETUP, &ay);
    }

    g_usleep(150000);

    WcUinput *dev = calloc(1, sizeof(WcUinput));
    dev->fd = fd;
    dev->screen_w = g_screen_w;
    dev->screen_h = g_screen_h;
    dev->has_abs = has_abs;
    return dev;
}

void wc_uinput_close(WcUinput *dev) {
    if (!dev) return;
    if (dev->fd >= 0) {
        ioctl(dev->fd, UI_DEV_DESTROY);
        close(dev->fd);
    }
    free(dev);
}

void wc_uinput_move_abs(WcUinput *dev, int x, int y) {
    if (!dev || !dev->has_abs) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= dev->screen_w) x = dev->screen_w - 1;
    if (y >= dev->screen_h) y = dev->screen_h - 1;
    emit(dev->fd, EV_ABS, ABS_X, x);
    emit(dev->fd, EV_ABS, ABS_Y, y);
    sync(dev->fd);
}

void wc_uinput_nudge(WcUinput *dev, int dx, int dy) {
    if (!dev) return;
    emit(dev->fd, EV_REL, REL_X, dx);
    emit(dev->fd, EV_REL, REL_Y, dy);
    sync(dev->fd);
}

static void click_once(WcUinput *dev, WcMouseButton btn, int hold_ms) {
    emit(dev->fd, EV_KEY, btn_code(btn), 1);
    sync(dev->fd);
    if (hold_ms > 0)
        g_usleep((gulong)hold_ms * 1000);
    emit(dev->fd, EV_KEY, btn_code(btn), 0);
    sync(dev->fd);
}

void wc_uinput_click(WcUinput *dev, const WcConfig *cfg) {
    if (!dev || !cfg) return;
    if (cfg->custom_location)
        wc_uinput_move_abs(dev, cfg->x, cfg->y);

    int hold_ms = cfg->hold ? cfg->hold_ms : 0;
    int total = cfg->click_type == WC_CLICK_DOUBLE ? 2 : 1;

    click_once(dev, cfg->button, hold_ms);
    wc_log_click(cfg, 1, total);
    if (cfg->click_type == WC_CLICK_DOUBLE) {
        g_usleep(50000);
        click_once(dev, cfg->button, hold_ms);
        wc_log_click(cfg, 2, total);
    }
}
