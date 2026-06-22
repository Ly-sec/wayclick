#pragma once

#include "config.h"

#include <glib.h>

void wc_log_init_daemon(void);
void wc_log(const char *fmt, ...) G_GNUC_PRINTF(1, 2);
void wc_log_click(const WcConfig *cfg, int click_num, int total_in_burst);
