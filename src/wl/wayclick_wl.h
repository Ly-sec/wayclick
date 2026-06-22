#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct wayclick_output {
    char name[64];
    int32_t x, y;
    int32_t width, height;
    int32_t scale;
} wayclick_output;

typedef struct wayclick_desktop {
    wayclick_output *outputs;
    size_t count;
    int32_t desktop_x, desktop_y;
    int32_t desktop_width, desktop_height;
} wayclick_desktop;

int wayclick_wl_query_desktop(wayclick_desktop *out);
void wayclick_wl_free_desktop(wayclick_desktop *out);

/* Layer-shell overlay; call query_cursor_resume after a uinput nudge if needed. */
int wayclick_wl_query_cursor(int32_t *x, int32_t *y);
int wayclick_wl_query_cursor_resume(int32_t *x, int32_t *y, int timeout_ms);
void wayclick_wl_query_cursor_cancel(void);

typedef struct wayclick_pick wayclick_pick;

wayclick_pick *wayclick_wl_pick_begin(int timeout_ms);
/* 0 continue, 1 picked, -2 cancelled, -1 error */
int wayclick_wl_pick_step(wayclick_pick *pick);
void wayclick_wl_pick_get_result(wayclick_pick *pick, int32_t *x, int32_t *y);
void wayclick_wl_pick_end(wayclick_pick *pick);

int wayclick_wl_pick_position(int32_t *x, int32_t *y, int timeout_ms);
void wayclick_wl_pick_position_cancel(void);

#ifdef __cplusplus
}
#endif
