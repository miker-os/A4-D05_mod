#include "stock_values.h"

#include "d05_map.h"
#include "d05_project.h"

extern volatile uint8_t d05_active, d05_ready, d05_track, d05_edit_group;
extern volatile uint8_t d05_subpage, d05_env_knobs, d05_cv_browser_active;
extern uint8_t d05_patch[D05_PATCH_SIZE];

enum {
    TRACK_LED_GROUP = 9,
    RED = 1, GREEN = 2, YELLOW = RED | GREEN,
    OVERLAY_ENABLED = 0x100,
    HALF_PERIOD_TICKS = 16,
};

typedef void (*LedSender)(unsigned group, unsigned value);
#define stock_led_sender ((LedSender)STOCK_LED_SEND_TARGET)
#define stock_flush_led_group ((void (*)(unsigned))0x4007349c)
#define stock_lock ((void (*)(void *))0x40001bc0)
#define stock_unlock ((void (*)(void *))0x40001cf2)
#define led_mutex ((void *)0x409125dc)

static volatile uint16_t group_overrides[TRACK_LED_GROUP + 1];

/* MKI native group/bit positions, with red first and green second.
   PERF and ARP have a single emitter and just one editor view. */
typedef struct { uint8_t group, red, green; } PageLed;
static const PageLed page_leds[D05_POS_COUNT] = {
    {6, 0x01, 0}, {6, 0x02, 0}, {6, 0x04, 0x08},
    {7, 0x80, 0x40}, {7, 0x10, 0x20}, {7, 0x01, 0x02},
    {7, 0x04, 0x08}, {8, 0x40, 0x80}, {8, 0x10, 0x20},
};
#define stock_led_groups ((volatile const uint8_t *)0x409125c0)

static uint8_t previous_group, blink_tick;

/* Stock keeps its own group state and send cache, including while the editor
 * substitutes the four track LEDs. */
void d05_led_sender(unsigned group, unsigned value)
{
    static const uint8_t masks[] = {0xff, 0xff, 0, 0, 0, 0, 0x0f, 0xff, 0xf0, 0xff};
    if (group <= TRACK_LED_GROUP) {
        unsigned overlay = group_overrides[group];
        if (overlay & OVERLAY_ENABLED)
            value = (value & ~masks[group]) | (overlay & 0xff);
    }
    stock_led_sender(group, value);
}

void d05_led_tick(void)
{
    uint16_t desired[TRACK_LED_GROUP + 1];
    ((void (*)(void *, unsigned))0x400753f8)(desired, sizeof desired);
    unsigned overlay = 0;
    unsigned group = d05_edit_group;
    int editor_visible = d05_active && !d05_cv_sound_view();
    if (editor_visible) {
        unsigned selection = d05_page_led(d05_track, d05_subpage, d05_env_knobs);
        const PageLed *led = &page_leds[selection / 2];
        desired[6] = desired[7] = desired[8] = OVERLAY_ENABLED;
        desired[led->group] |= (selection & 1) && led->green ? led->green : led->red;
    }
    if (d05_cv_browser_active) {
        /* The MKI step groups are monochrome, one native red bit per step. */
        uint16_t banks = d05_drive_typed_banks();
        desired[0] = OVERLAY_ENABLED | (banks & 0xff);
        desired[1] = OVERLAY_ENABLED | (banks >> 8);
    }
    if (editor_visible) {
        /* Stock MKI group 9 orders the two-bit pairs TRK2, TRK1, TRK4, TRK3. */
        static const uint8_t shift[] = {2, 0, 6, 4};
        if (group != previous_group)
            blink_tick = 0;
        int blink_on = !(blink_tick & HALF_PERIOD_TICKS);
        if (group)
            ++blink_tick;
        previous_group = group;
        overlay = OVERLAY_ENABLED;

        for (unsigned track = 0; track < D05_FX; ++track) {
            unsigned member = group & (1u << track);
            if (member && !blink_on)
                continue;
            if (!d05_ready) {
                if (track == d05_track)
                    overlay |= RED << shift[track];
                continue;
            }
            unsigned enabled = d05_patch[d05_mute_address(track)] & (1u << (track & 1));
            unsigned color = track == d05_track ? (enabled ? RED : YELLOW) :
                             enabled ? GREEN : member ? YELLOW : 0;
            overlay |= color << shift[track];
        }
    } else {
        previous_group = 0;
        blink_tick = 0;
    }

    desired[TRACK_LED_GROUP] = overlay;
    unsigned changed = 0;
    for (unsigned i = 0; i <= TRACK_LED_GROUP; ++i)
        if (group_overrides[i] != desired[i])
            changed |= 1u << i;
    if (!changed)
        return;
    stock_lock(led_mutex);
    for (unsigned i = 0; i <= TRACK_LED_GROUP; ++i) {
        if (changed & (1u << i)) {
            group_overrides[i] = desired[i];
            stock_flush_led_group(i);
        }
    }
    stock_unlock(led_mutex);
}
