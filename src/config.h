#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    WC_BTN_LEFT = 0,
    WC_BTN_RIGHT,
    WC_BTN_MIDDLE,
} WcMouseButton;

typedef enum {
    WC_CLICK_SINGLE = 0,
    WC_CLICK_DOUBLE,
} WcClickType;

typedef struct WcConfig {
    int hours;
    int minutes;
    int seconds;
    int milliseconds;
    WcMouseButton button;
    WcClickType click_type;
    int repeat_count; /* 0 = infinite */
    bool custom_location;
    int x;
    int y;
    bool random_interval;
    int random_ms;
    bool hold;
    int hold_ms;
} WcConfig;

void wc_config_defaults(WcConfig *cfg);
int wc_config_load(WcConfig *cfg);
int wc_config_save(const WcConfig *cfg);
char *wc_config_path(void);
char *wc_pid_path(void);
int wc_config_interval_ms(const WcConfig *cfg);
char *wc_config_describe(const WcConfig *cfg);
