#ifndef D05_PANEL_H
#define D05_PANEL_H

#include <stdint.h>

enum {
    D05_PANEL_CLOSED,
    D05_PANEL_STORE,
    D05_PANEL_OVERWRITE,
    D05_PANEL_NO_PATCH,
    D05_PANEL_DESTINATION,
    D05_PANEL_SAVE_FAILED,
    D05_PANEL_NAME,
};

extern volatile uint8_t d05_panel_mode;
extern uint8_t d05_panel_frame;
int d05_panel_encoder(int delta);
void d05_panel_draw(uint8_t *fb);

void d05_panel_service(void);
void d05_show_status(const char *text);
const char *d05_cv_name(void);
int d05_panel_key(void *view, const void *event);
int d05_ui_stock_text(uint8_t *fb, int x, int y, const char *text, int count);
void d05_ui_pixel(uint8_t *fb, unsigned x, unsigned y, unsigned color);
void d05_ui_text(uint8_t *fb, unsigned x, unsigned y, const char *label,
                 unsigned limit, unsigned color);

int d05_cv_selected(void);

#endif
