#include "config.h"
#include "daemon.h"
#include "gui.h"
#include "wl/wayclick_wl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [options]\n"
        "\n"
        "  (no args)         Open the GUI\n"
        "  --start           Start clicking in the background\n"
        "  --stop            Stop the background clicker\n"
        "  --toggle          Start or stop\n"
        "  --status          Print running state\n"
        "  --get-pos         Print cursor position (layer-shell)\n"
        "  --outputs         List monitors via wl_output\n"
        "  -h, --help        Show this help\n"
        "\n"
        "Interval flags (with --start): --hours --minutes --seconds --ms\n"
        "Click flags: --button left|right|middle  --type single|double\n"
        "             --repeat N  --x N --y N  --random MS  --hold MS\n",
        prog);
}

static int apply_cli_flags(WcConfig *cfg, int argc, char **argv) {
    bool touched = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hours") == 0 && i + 1 < argc) {
            cfg->hours = atoi(argv[++i]); touched = true;
        } else if (strcmp(argv[i], "--minutes") == 0 && i + 1 < argc) {
            cfg->minutes = atoi(argv[++i]); touched = true;
        } else if (strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
            cfg->seconds = atoi(argv[++i]); touched = true;
        } else if ((strcmp(argv[i], "--ms") == 0 || strcmp(argv[i], "--milliseconds") == 0) && i + 1 < argc) {
            cfg->milliseconds = atoi(argv[++i]); touched = true;
        } else if (strcmp(argv[i], "--button") == 0 && i + 1 < argc) {
            const char *b = argv[++i];
            if (strcmp(b, "right") == 0) cfg->button = WC_BTN_RIGHT;
            else if (strcmp(b, "middle") == 0) cfg->button = WC_BTN_MIDDLE;
            else cfg->button = WC_BTN_LEFT;
            touched = true;
        } else if (strcmp(argv[i], "--type") == 0 && i + 1 < argc) {
            cfg->click_type = strcmp(argv[++i], "double") == 0 ? WC_CLICK_DOUBLE : WC_CLICK_SINGLE;
            touched = true;
        } else if (strcmp(argv[i], "--repeat") == 0 && i + 1 < argc) {
            cfg->repeat_count = atoi(argv[++i]); touched = true;
        } else if (strcmp(argv[i], "--x") == 0 && i + 1 < argc) {
            cfg->x = atoi(argv[++i]); cfg->custom_location = true; touched = true;
        } else if (strcmp(argv[i], "--y") == 0 && i + 1 < argc) {
            cfg->y = atoi(argv[++i]); cfg->custom_location = true; touched = true;
        } else if (strcmp(argv[i], "--random") == 0 && i + 1 < argc) {
            cfg->random_ms = atoi(argv[++i]); cfg->random_interval = true; touched = true;
        } else if (strcmp(argv[i], "--hold") == 0 && i + 1 < argc) {
            cfg->hold_ms = atoi(argv[++i]); cfg->hold = true; touched = true;
        }
    }
    return touched ? 0 : -1;
}

int main(int argc, char **argv) {
    if (argc > 1 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        usage(argv[0]);
        return 0;
    }

    WcConfig cfg;
    wc_config_load(&cfg);
    apply_cli_flags(&cfg, argc, argv);

    if (argc > 1 && strcmp(argv[1], "--get-pos") == 0) {
        int32_t x = 0, y = 0;
        if (wayclick_wl_query_cursor(&x, &y) != 0) {
            fprintf(stderr, "wayclick: cursor position unavailable (needs layer-shell)\n");
            return 1;
        }
        printf("%d,%d\n", x, y);
        return 0;
    }

    if (argc > 1 && strcmp(argv[1], "--outputs") == 0) {
        wayclick_desktop desk = {0};
        if (wayclick_wl_query_desktop(&desk) != 0) {
            fprintf(stderr, "wayclick: could not query outputs\n");
            return 1;
        }
        printf("desktop %dx%d at (%d,%d)\n",
            desk.desktop_width, desk.desktop_height, desk.desktop_x, desk.desktop_y);
        for (size_t i = 0; i < desk.count; i++) {
            wayclick_output *o = &desk.outputs[i];
            printf("  %s: %dx%d at (%d,%d) scale=%d\n",
                o->name[0] ? o->name : "output",
                o->width, o->height, o->x, o->y, o->scale);
        }
        wayclick_wl_free_desktop(&desk);
        return 0;
    }

    if (argc > 1 && strcmp(argv[1], "--start") == 0)
        return wc_daemon_start(&cfg);
    if (argc > 1 && strcmp(argv[1], "--stop") == 0)
        return wc_daemon_stop();
    if (argc > 1 && strcmp(argv[1], "--toggle") == 0)
        return wc_daemon_toggle(&cfg);
    if (argc > 1 && strcmp(argv[1], "--status") == 0)
        return wc_daemon_status();

    return wc_gui_run(argc, argv);
}
