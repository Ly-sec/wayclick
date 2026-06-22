#include "log.h"

#include <glib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void wc_log_init_daemon(void) {
    setvbuf(stderr, NULL, _IOLBF, 0);

    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *ts = g_date_time_format(now, "%Y-%m-%d %H:%M:%S");
    fprintf(stderr, "\n--- wayclick started %s ---\n", ts);
}

void wc_log(const char *fmt, ...) {
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *ts = g_date_time_format(now, "%H:%M:%S");

    va_list ap;
    va_start(ap, fmt);
    g_autofree char *body = g_strdup_vprintf(fmt, ap);
    va_end(ap);

    fprintf(stderr, "[%s] %s\n", ts, body);
}

static const char *btn_name(WcMouseButton b) {
    switch (b) {
    case WC_BTN_LEFT: return "left";
    case WC_BTN_RIGHT: return "right";
    case WC_BTN_MIDDLE: return "middle";
    }
    return "left";
}

void wc_log_click(const WcConfig *cfg, int click_num, int total_in_burst) {
    if (!cfg)
        return;

    g_autofree char *where = NULL;
    if (cfg->custom_location)
        where = g_strdup_printf("at (%d, %d)", cfg->x, cfg->y);
    else
        where = g_strdup("at cursor");

    if (total_in_burst > 1)
        wc_log("click %s %s %s (%d/%d)", btn_name(cfg->button),
            cfg->click_type == WC_CLICK_DOUBLE ? "double" : "single",
            where, click_num, total_in_burst);
    else
        wc_log("click %s %s %s", btn_name(cfg->button),
            cfg->click_type == WC_CLICK_DOUBLE ? "double" : "single", where);
}
