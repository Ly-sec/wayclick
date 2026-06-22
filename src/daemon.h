#pragma once

#include "config.h"
#include <stdbool.h>
#include <sys/types.h>

bool wc_daemon_is_running(void);
pid_t wc_daemon_pid(void);
int wc_daemon_start(const WcConfig *cfg);
int wc_daemon_start_async(const WcConfig *cfg);
void wc_daemon_request_stop(void);
int wc_daemon_stop(void);
int wc_daemon_toggle(const WcConfig *cfg);
int wc_daemon_status(void);
