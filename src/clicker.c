#include "clicker.h"

#include "log.h"
#include "uinput.h"

#include <glib.h>
#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;
static volatile sig_atomic_t g_reload = 0;

static void on_signal(int sig) {
    if (sig == SIGHUP)
        g_reload = 1;
    else
        g_running = 0;
}

static int jitter_ms(const WcConfig *cfg) {
    if (!cfg->random_interval || cfg->random_ms <= 0)
        return 0;
    return (rand() % (cfg->random_ms * 2 + 1)) - cfg->random_ms;
}

static void sleep_interruptible(int ms) {
    while (ms > 0 && g_running) {
        int chunk = ms > 40 ? 40 : ms;
        g_usleep((gulong)chunk * 1000);
        ms -= chunk;
    }
}

int wc_clicker_run(const WcConfig *cfg) {
    struct sigaction sa = {.sa_handler = on_signal};
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);

    WcConfig local = *cfg;
    WcUinput *dev = wc_uinput_open(local.custom_location);
    if (!dev)
        return 1;

    int remaining = local.repeat_count;
    while (g_running) {
        if (g_reload) {
            wc_config_load(&local);
            g_reload = 0;
        }

        wc_uinput_click(dev, &local);

        if (remaining > 0) {
            remaining--;
            if (remaining == 0)
                break;
        }

        int wait_ms = wc_config_interval_ms(&local) + jitter_ms(&local);
        if (wait_ms < 1)
            wait_ms = 1;
        sleep_interruptible(wait_ms);
    }

    wc_log("stopped");
    wc_uinput_close(dev);
    return 0;
}
