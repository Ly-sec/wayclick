#pragma once

#include "config.h"
#include <stdbool.h>

typedef struct WcUinput WcUinput;

WcUinput *wc_uinput_open(bool absolute);
void wc_uinput_close(WcUinput *dev);
void wc_uinput_move_abs(WcUinput *dev, int x, int y);
void wc_uinput_nudge(WcUinput *dev, int dx, int dy);
void wc_uinput_click(WcUinput *dev, const WcConfig *cfg);
int wc_uinput_screen_width(void);
int wc_uinput_screen_height(void);
