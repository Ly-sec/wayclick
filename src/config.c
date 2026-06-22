#include "config.h"

#include <gio/gio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wc_config_defaults(WcConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->milliseconds = 100;
    cfg->button = WC_BTN_LEFT;
    cfg->click_type = WC_CLICK_SINGLE;
}

char *wc_config_path(void) {
    return g_build_filename(g_get_user_config_dir(), "wayclick", "config.ini", NULL);
}

char *wc_pid_path(void) {
    const char *runtime = g_get_user_runtime_dir();
    return g_build_filename(runtime, "wayclick.pid", NULL);
}

static const char *btn_name(WcMouseButton b) {
    switch (b) {
    case WC_BTN_LEFT: return "left";
    case WC_BTN_RIGHT: return "right";
    case WC_BTN_MIDDLE: return "middle";
    }
    return "left";
}

static WcMouseButton btn_from(const char *s) {
    if (!s) return WC_BTN_LEFT;
    if (g_strcmp0(s, "right") == 0) return WC_BTN_RIGHT;
    if (g_strcmp0(s, "middle") == 0) return WC_BTN_MIDDLE;
    return WC_BTN_LEFT;
}

static const char *click_name(WcClickType t) {
    return t == WC_CLICK_DOUBLE ? "double" : "single";
}

static WcClickType click_from(const char *s) {
    if (s && g_strcmp0(s, "double") == 0) return WC_CLICK_DOUBLE;
    return WC_CLICK_SINGLE;
}

int wc_config_load(WcConfig *cfg) {
    wc_config_defaults(cfg);
    g_autofree char *path = wc_config_path();
    if (!g_file_test(path, G_FILE_TEST_EXISTS))
        return 0;

    g_autoptr(GKeyFile) kf = g_key_file_new();
    GError *err = NULL;
    if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, &err)) {
        g_warning("config: %s", err->message);
        g_clear_error(&err);
        return -1;
    }

    cfg->hours = (int)g_key_file_get_integer(kf, "interval", "hours", NULL);
    cfg->minutes = (int)g_key_file_get_integer(kf, "interval", "minutes", NULL);
    cfg->seconds = (int)g_key_file_get_integer(kf, "interval", "seconds", NULL);
    cfg->milliseconds = (int)g_key_file_get_integer(kf, "interval", "milliseconds", NULL);
    if (cfg->milliseconds == 0 && cfg->hours == 0 && cfg->minutes == 0 && cfg->seconds == 0)
        cfg->milliseconds = 100;

    cfg->button = btn_from(g_key_file_get_string(kf, "click", "button", NULL));
    cfg->click_type = click_from(g_key_file_get_string(kf, "click", "type", NULL));
    cfg->repeat_count = (int)g_key_file_get_integer(kf, "click", "repeat", NULL);

    cfg->custom_location = g_key_file_get_boolean(kf, "location", "custom", NULL);
    cfg->x = (int)g_key_file_get_integer(kf, "location", "x", NULL);
    cfg->y = (int)g_key_file_get_integer(kf, "location", "y", NULL);

    cfg->random_interval = g_key_file_get_boolean(kf, "extra", "random", NULL);
    cfg->random_ms = (int)g_key_file_get_integer(kf, "extra", "random_ms", NULL);
    cfg->hold = g_key_file_get_boolean(kf, "extra", "hold", NULL);
    cfg->hold_ms = (int)g_key_file_get_integer(kf, "extra", "hold_ms", NULL);
    return 0;
}

int wc_config_save(const WcConfig *cfg) {
    g_autofree char *path = wc_config_path();
    g_autofree char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);

    g_autoptr(GKeyFile) kf = g_key_file_new();
    g_key_file_set_integer(kf, "interval", "hours", cfg->hours);
    g_key_file_set_integer(kf, "interval", "minutes", cfg->minutes);
    g_key_file_set_integer(kf, "interval", "seconds", cfg->seconds);
    g_key_file_set_integer(kf, "interval", "milliseconds", cfg->milliseconds);
    g_key_file_set_string(kf, "click", "button", btn_name(cfg->button));
    g_key_file_set_string(kf, "click", "type", click_name(cfg->click_type));
    g_key_file_set_integer(kf, "click", "repeat", cfg->repeat_count);
    g_key_file_set_boolean(kf, "location", "custom", cfg->custom_location);
    g_key_file_set_integer(kf, "location", "x", cfg->x);
    g_key_file_set_integer(kf, "location", "y", cfg->y);
    g_key_file_set_boolean(kf, "extra", "random", cfg->random_interval);
    g_key_file_set_integer(kf, "extra", "random_ms", cfg->random_ms);
    g_key_file_set_boolean(kf, "extra", "hold", cfg->hold);
    g_key_file_set_integer(kf, "extra", "hold_ms", cfg->hold_ms);

    g_autofree char *data = g_key_file_to_data(kf, NULL, NULL);
    return g_file_set_contents(path, data, -1, NULL) ? 0 : -1;
}

int wc_config_interval_ms(const WcConfig *cfg) {
    return cfg->hours * 3600000 + cfg->minutes * 60000 +
           cfg->seconds * 1000 + cfg->milliseconds;
}

char *wc_config_describe(const WcConfig *cfg) {
    GString *s = g_string_new(NULL);
    g_string_append_printf(s, "interval=%dh %dm %ds %dms, button=%s, type=%s",
        cfg->hours, cfg->minutes, cfg->seconds, cfg->milliseconds,
        btn_name(cfg->button), click_name(cfg->click_type));
    if (cfg->repeat_count > 0)
        g_string_append_printf(s, ", repeat=%d", cfg->repeat_count);
    if (cfg->custom_location)
        g_string_append_printf(s, ", pos=(%d,%d)", cfg->x, cfg->y);
    if (cfg->random_interval && cfg->random_ms > 0)
        g_string_append_printf(s, ", random=+/-%dms", cfg->random_ms);
    if (cfg->hold && cfg->hold_ms > 0)
        g_string_append_printf(s, ", hold=%dms", cfg->hold_ms);
    return g_string_free(s, FALSE);
}
