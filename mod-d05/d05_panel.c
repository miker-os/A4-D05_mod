#include "stock_values.h"

#include "d05_panel.h"
#include "d05_map.h"
#include "d05_project.h"

extern volatile uint8_t d05_active;
extern volatile uint32_t d05_patch_revision;
void d05_clear_patch(void);
typedef struct {
    uint32_t header[3], key, flags, repeat;
} PanelKey;

#define stock_key ((void (*)(void *, const PanelKey *))0x40095f88)
#define stock_context ((void *(*)(void))0x4012e890)
#define track_model ((void *(*)(void *))0x400a21f6)
#define current_track ((unsigned (*)(void *))0x400aab78)
#define stock_copy ((void (*)(void *, const void *, unsigned))0x40075ab8)
#define stock_key_held ((unsigned (*)(unsigned))0x40062872)
#define SAVE_CODE __attribute__((section(".save.text"), noinline))

enum {
    KEY_C1 = 0x10, KEY_D1 = 0x12, KEY_LEFT = 0x40, KEY_RIGHT = 0x41,
    KEY_UP = 0x42, KEY_DOWN = 0x43, KEY_YES = 0x44, KEY_NO = 0x45,
    KEY_PRESS = 1, KEY_FUNC = 2, KEY_REPEAT = 8, KEY_RELEASE = 0x10,
};

static uint8_t swallowed_key;
static uint16_t bank_keys;
static uint8_t edit_save;
volatile uint8_t d05_panel_mode;
uint8_t d05_panel_frame;
uint16_t d05_panel_slot;
static uint8_t store_on_drive, name_cursor, replace_confirmed;
static uint32_t save_revision;
static char sound_name[16];
volatile uint8_t d05_kit_menu;
static uint8_t highlighted;
static PanelKey browser_key;
static void *browser_view;
static uint8_t *native_kit_menu;
static uint8_t browser_close_pending;

enum { KIT_LEGACY = 1, KIT_ASSIGN = 2 };
static uint8_t kit_error;
static uint8_t kit_target;

static unsigned has_legacy(void)
{
    return d05_legacy_record(0) || d05_legacy_record(1) || d05_legacy_record(2);
}

static int open_kit_menu(unsigned mode)
{
    unsigned slot = d05_current_kit_index();
    if (slot >= D05_KIT_SLOTS)
        return 0;
    kit_target = slot;
    highlighted = 0;
    kit_error = 0;
    d05_kit_menu = mode;
    return 1;
}

void d05_kit_toggle(void)
{
    unsigned slot = d05_current_kit_index();
    if (slot >= D05_KIT_SLOTS)
        return;
    if (d05_kit_loading()) {
        d05_show_status("D05 KIT LOADING");
        return;
    }
    unsigned enable = !d05_kit_enabled(slot);
    if (!d05_kit_enable(slot, enable)) {
        d05_show_status("D05 KIT CHANGE FAILED");
        return;
    }
    if (enable)
        d05_kit_note_reload();
    /* Invalidate the native menu view after the dynamic label changes. */
    ((void (*)(void *))0x4005fc58)(native_kit_menu+56);
}

const char *d05_kit_label(void)
{
    if (d05_kit_loading())
        return "D05 KIT LOADING";
    return d05_kit_enabled(d05_current_kit_index()) ? "D05 KIT ON" : "D05 KIT OFF";
}

int d05_kit_menu_count(const uintptr_t *menu)
{
    int count = (menu[2]-menu[1])/8;
    if (count && menu[0] == 0x4018b814 && (unsigned)d05_current_kit_index() >= D05_KIT_SLOTS)
        --count;
    return count;
}

extern void d05_stock_kit_label(void);

typedef struct {
    void *state[2];
    int (*manager)(void *, const void *, unsigned);
    void (*invoke)(void);
} KitAction;

static int stateless_manager(void *dst, const void *src, unsigned op)
{
    (void)dst;
    (void)src;
    (void)op;
    return 0;
}

void d05_append_kit_option(void *menu)
{
    static const KitAction label = {{0,0}, stateless_manager, d05_stock_kit_label};
    static const KitAction action = {{0,0}, stateless_manager, d05_kit_toggle};
    static const KitAction empty = {{0,0}, 0, 0};
    void *item = ((void *(*)(unsigned))0x400635a0)(84);
    if (!item)
        return;
    ((void (*)(void *, const KitAction *, const KitAction *, const KitAction *,
               const KitAction *, unsigned, int, unsigned))0x4005aa1c)
        (item, &label, &action, &empty, &empty, 0, -1, 8);
    ((void (*)(void *, void *))0x4005a252)(menu, item);
    native_kit_menu = menu;
}

static int confirm_kit_menu(void)
{
    if (d05_kit_menu == KIT_LEGACY) {
        if (d05_legacy_record(highlighted))
            d05_kit_menu = KIT_ASSIGN;
        return 0;
    }
    int saved = d05_legacy_assign(highlighted, kit_target);
    kit_error = !saved;
    return saved;
}

const char d05_clear_label[] = "CLEAR D05 SOUND";
const char d05_clear_question[] = "CLEAR D05 SOUND?";
const char d05_track_label[] = "D05";
const char d05_channel_label[] = "TRACK D05 CHANNEL";

int d05_cv_selected(void)
{
    return current_track(track_model(stock_context())) == D05_CV;
}

static void choose_save_slot(void)
{
    d05_panel_slot = store_on_drive ? D05_DRIVE_SLOTS - 1 : D05_POOL_SLOTS - 1;
    if (!store_on_drive) {
        while (d05_panel_slot && d05_library_slot_name(0, d05_panel_slot))
            --d05_panel_slot;
        if (d05_library_slot_name(0, d05_panel_slot))
            d05_panel_slot = D05_POOL_SLOTS - 1;
    }
    d05_panel_mode = D05_PANEL_STORE;
}

static void choose_save_name(int confirmed)
{
    if (store_on_drive && !d05_drive_slot_writable(d05_panel_slot)) {
        d05_panel_mode = D05_PANEL_SAVE_FAILED;
        return;
    }
    if (!confirmed && d05_library_slot_name(store_on_drive, d05_panel_slot)) {
        d05_panel_mode = D05_PANEL_OVERWRITE;
        return;
    }
    replace_confirmed = confirmed;
    const char *name = d05_cv_name();
    for (unsigned i = 0, end = 0; i < sizeof sound_name; ++i) {
        end = end || !name[i];
        sound_name[i] = end ? 0 : name[i];
    }
    name_cursor = 0;
    d05_panel_mode = D05_PANEL_NAME;
}

static void commit_sound(void)
{
    if (!d05_working_ready() || save_revision != d05_patch_revision) {
        d05_panel_mode = D05_PANEL_NO_PATCH;
        return;
    }
    unsigned end = sizeof sound_name - 1;
    while (end && (sound_name[end-1] == ' ' || !sound_name[end-1]))
        --end;
    if (!end)
        return;
    sound_name[end] = 0;
    d05_panel_mode = d05_store_working_sound(store_on_drive, d05_panel_slot,
                                             replace_confirmed, sound_name) ?
        D05_PANEL_CLOSED : D05_PANEL_SAVE_FAILED;
}

static void adjust_save(int step)
{
    if (d05_panel_mode == D05_PANEL_DESTINATION) {
        store_on_drive = step > 0;
    } else if (d05_panel_mode == D05_PANEL_STORE) {
        int next = d05_panel_slot + step;
        int limit = store_on_drive ? D05_DRIVE_SLOTS : D05_POOL_SLOTS;
        d05_panel_slot = next < 0 ? 0 : next >= limit ? limit - 1 : next;
    } else if (d05_panel_mode == D05_PANEL_NAME) {
        static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
        const char *letter = alphabet;
        while (*letter && *letter != sound_name[name_cursor])
            ++letter;
        const unsigned count = sizeof alphabet - 1;
        sound_name[name_cursor] = alphabet[(letter - alphabet + count + step) % count];
    }
    ++d05_panel_frame;
}

int d05_panel_encoder(int delta)
{
    if (!d05_panel_mode)
        return 0;
    if (delta)
        adjust_save(delta > 0 ? 1 : -1);
    return 1;
}

static SAVE_CODE void save_key(unsigned key, unsigned flags)
{
    unsigned mode = d05_panel_mode;
    if (key == KEY_NO && !(flags & KEY_REPEAT)) {
        d05_panel_mode = mode == D05_PANEL_STORE ? (edit_save ? D05_PANEL_CLOSED : D05_PANEL_DESTINATION) :
            mode == D05_PANEL_OVERWRITE || mode == D05_PANEL_NAME ||
            mode == D05_PANEL_SAVE_FAILED ? D05_PANEL_STORE : D05_PANEL_CLOSED;
    } else if (key == KEY_YES && !(flags & KEY_REPEAT)) {
        if (mode == D05_PANEL_DESTINATION)
            choose_save_slot();
        else if (mode == D05_PANEL_STORE || mode == D05_PANEL_OVERWRITE)
            choose_save_name(mode == D05_PANEL_OVERWRITE);
        else if (mode == D05_PANEL_NAME)
            commit_sound();
        else if (mode == D05_PANEL_NO_PATCH)
            d05_panel_mode = D05_PANEL_CLOSED;
    } else if (key == KEY_UP || key == KEY_DOWN) {
        adjust_save(mode == D05_PANEL_NAME ?
                    (key == KEY_UP ? 1 : -1) : (key == KEY_UP ? -1 : 1));
    } else if (key == KEY_LEFT || key == KEY_RIGHT) {
        if (mode == D05_PANEL_NAME) {
            if (key == KEY_LEFT && name_cursor)
                --name_cursor;
            if (key == KEY_RIGHT && name_cursor < sizeof sound_name - 2) {
                if (!sound_name[name_cursor])
                    sound_name[name_cursor] = ' ';
                ++name_cursor;
            }
        } else {
            int step = (mode == D05_PANEL_STORE && store_on_drive) ? 256 : 1;
            adjust_save(key == KEY_LEFT ? -step : step);
        }
    }
    if (!d05_panel_mode)
        swallowed_key = key;
    ++d05_panel_frame;
}

const char *d05_cv_name(void)
{
    const char *name = d05_audition_name();
    return name ? name : "INIT";
}

void d05_show_status(const char *text)
{
    void *status = ((void *(*)(void))0x401305a8)();
    ((void (*)(void *, const char *, ...))0x40021774)(status, "%s", text);
}

/* Called by the stock CV page's confirmation callback. */
void d05_panel_clear(unsigned confirmed)
{
    if ((uint8_t)confirmed)
        d05_clear_patch();
}

int d05_panel_key(void *view, const void *raw)
{
    const PanelKey *event = raw;
    unsigned key = event->key;
    unsigned pressed = event->flags & KEY_PRESS;

    if (key < 16) {
        unsigned bit = 1u << key;
        if (bank_keys & bit) {
            if (!pressed)
                bank_keys &= ~bit;
            return 1;
        }
        if (pressed && !(event->flags & (KEY_REPEAT | KEY_FUNC)) && d05_drive_focus()) {
            bank_keys |= bit;
            d05_select_bank(key);
            return 1;
        }
    }
    if (swallowed_key && key == swallowed_key) {
        if (!pressed)
            swallowed_key = 0;
        return 1;
    }

    if (d05_panel_mode) {
        if (pressed)
            save_key(key, event->flags);
        return 1;
    }

    if (d05_kit_menu) {
        if (!pressed)
            return 1;
        switch (key) {
        case KEY_UP:
        case KEY_LEFT:
            if (d05_kit_menu != KIT_ASSIGN && highlighted)
                --highlighted;
            break;
        case KEY_DOWN:
        case KEY_RIGHT:
            if (d05_kit_menu != KIT_ASSIGN && highlighted+1u < 3)
                ++highlighted;
            break;
        case KEY_NO:
            d05_kit_menu = 0;
            swallowed_key = key;
            break;
        case KEY_YES:
            if (!(event->flags & KEY_REPEAT) && confirm_kit_menu()) {
                d05_kit_menu = 0;
                swallowed_key = key;
            }
            break;
        }
        return 1;
    }

    if (d05_cv_browser_visible()) {
        if (key == 0x84 && active_drive_browser())
            return 1;
        if (key == KEY_YES) {
            stock_copy(&browser_key, event, sizeof browser_key);
            browser_view = view;
        }
        return 0;
    }

    if (key == KEY_D1 && (event->flags & (KEY_PRESS | KEY_FUNC | KEY_REPEAT)) == KEY_PRESS &&
        stock_key_held(KEY_YES) && d05_track_view() && (d05_active || d05_cv_selected())) {
        edit_save = d05_active;
        store_on_drive = edit_save && d05_last_drive;
        save_revision = d05_patch_revision;
        d05_panel_mode = d05_working_ready() ? D05_PANEL_DESTINATION : D05_PANEL_NO_PATCH;
        if (edit_save && d05_panel_mode == D05_PANEL_DESTINATION) {
            unsigned count = store_on_drive ? D05_DRIVE_SLOTS : D05_POOL_SLOTS;
            unsigned start = store_on_drive ? d05_last_slot & ~255u : 0;
            d05_panel_slot = d05_last_slot;
            for (unsigned i = 0; i < count; ++i) {
                unsigned slot = (start + i) % count;
                if (!d05_library_slot_name(store_on_drive, slot) &&
                    (!store_on_drive || d05_drive_slot_writable(slot))) {
                    d05_panel_slot = slot;
                    break;
                }
            }
            d05_panel_mode = D05_PANEL_STORE;
        }
        ++d05_panel_frame;
        swallowed_key = key;
        return 1;
    }

    if (!pressed || (event->flags & (KEY_REPEAT | KEY_FUNC)) != KEY_FUNC ||
        !d05_track_view() || !d05_cv_selected())
        return 0;
    if (key == KEY_D1 && !d05_active) {
        d05_open_cv_browser();
    } else if (key == KEY_YES && !d05_active && has_legacy() && open_kit_menu(KIT_LEGACY)) {
        highlighted = d05_legacy_selected();
    } else {
        return 0;
    }
    swallowed_key = key;
    return 1;
}

/* Called at the native assignment callbacks, after source menu handling. */
int d05_browser_confirm(uint8_t *browser)
{
    if (!browser_view || browser_close_pending || !d05_browser_load_working(browser))
        return 0;
    browser_close_pending = 1;
    return 1;
}

void d05_panel_service(void)
{
    if (d05_panel_mode && !d05_track_view())
        d05_panel_mode = D05_PANEL_CLOSED;
    if (!browser_close_pending)
        return;

    browser_close_pending = 0;
    void *view = browser_view;
    browser_view = 0;
    if (d05_cv_browser_visible()) {
        /* Use native NO after the assignment callback and dispatcher return.
           This keeps synth assignment and its cleanup frame out of the path. */
        browser_key.key = KEY_NO;
        browser_key.flags = KEY_PRESS;
        stock_key(view, &browser_key);
        browser_key.flags = KEY_RELEASE;
        stock_key(view, &browser_key);
    }
    d05_send_working_patch();
}

unsigned d05_kit_menu_frame(void)
{
    return 1 + d05_kit_menu*8 + highlighted*2 + kit_error;
}

static void option_row(uint8_t *fb, unsigned y, const char *label, int selected)
{
    if (selected)
        for (unsigned x = 1; x < 121; ++x)
            for (unsigned row = 0; row < 7; ++row)
                d05_ui_pixel(fb, x, y-1+row, 1);
    d05_ui_text(fb, 3, y, label, 28, !selected);
}

void SAVE_CODE d05_panel_draw(uint8_t *fb)
{
    for (unsigned i = 0; i < 122*4; ++i)
        fb[i] = 0;
    switch (d05_panel_mode) {
    case D05_PANEL_DESTINATION:
        d05_ui_text(fb, 3, 1, STOCK_LABEL_SAVE_SOUND, 10, 1);
        option_row(fb, 12, STOCK_LABEL_SOUND_POOL, !store_on_drive);
        option_row(fb, 22, STOCK_LABEL_DRIVE, store_on_drive);
        break;
    case D05_PANEL_STORE: {
        unsigned limit = store_on_drive ? D05_DRIVE_SLOTS : D05_POOL_SLOTS;
        unsigned first = d05_panel_slot;
        if (edit_save && first)
            --first;
        if (first > limit - 4)
            first = limit - 4;
        for (unsigned row = 0; row < 4; ++row) {
            unsigned slot = first + row;
            unsigned number = (slot & 255) + 1;
            char label[] = {'A'+(slot >> 8), ':', '0'+number/100,
                '0'+number/10%10, '0'+number%10, 0};
            int selected = slot == d05_panel_slot;
            unsigned y = 1 + row*8;
            const char *name = d05_library_slot_name(store_on_drive, slot);
            if (edit_save && !store_on_drive)
                label[0] = ' ';
            option_row(fb, y, label, selected);
            d05_ui_text(fb, 34, y, name ? name : STOCK_LABEL_EMPTY, 15, !selected);
        }
        break;
    }
    case D05_PANEL_OVERWRITE:
        d05_ui_text(fb, 3, 3, "REPLACE SOUND?", 14, 1);
        d05_ui_text(fb, 3, 23, "YES REPLACE  NO BACK", 20, 1);
        break;
    case D05_PANEL_NAME:
        d05_ui_text(fb, 3, 3, STOCK_LABEL_SOUND_NAME, 16, 1);
        d05_ui_text(fb, 3, 15, sound_name, 15, 1);
        for (unsigned x = 0; x < 3; ++x)
            d05_ui_pixel(fb, 3 + 4*name_cursor + x, 21, 1);
        break;
    case D05_PANEL_NO_PATCH:
        d05_ui_text(fb, 3, 3, "NO WORKING D05 SOUND", 20, 1);
        break;
    case D05_PANEL_SAVE_FAILED:
        d05_ui_text(fb, 3, 3, "CANNOT SAVE SOUND", 17, 1);
        d05_ui_text(fb, 3, 23, "NO BACK", 7, 1);
        break;
    }
}

void d05_draw_kit_menu(uint8_t *fb)
{
    for (unsigned i = 0; i < 122*4; ++i)
        fb[i] = 0;
    const char number[] = {'0'+(kit_target+1)/10, '0'+(kit_target+1)%10, 0};
    d05_ui_text(fb, 96, 1, "KIT", 3, 1);
    d05_ui_text(fb, 110, 1, number, 2, 1);
    if (kit_error) {
        d05_ui_text(fb, 3, 1, "D-05 SAVE FAILED", 20, 1);
        d05_ui_text(fb, 3, 14, "CHECK PROJECT STORAGE", 25, 1);
        return;
    }
    if (d05_kit_menu == KIT_ASSIGN) {
        const uint8_t *record = d05_legacy_record(highlighted);
        d05_ui_text(fb, 3, 1, "ASSIGN LEGACY SOUND?", 22, 1);
        d05_ui_text(fb, 3, 13, record ? (const char *)record+12 : "INIT", 15, 1);
        d05_ui_text(fb, 3, 24, "YES CONFIRM  NO CANCEL", 24, 1);
    } else if (d05_kit_menu == KIT_LEGACY) {
        d05_ui_text(fb, 3, 1, "LEGACY SOUNDS", 20, 1);
        for (unsigned i = 0; i < 3; ++i) {
            const uint8_t *record = d05_legacy_record(i);
            unsigned y = 9+i*8;
            option_row(fb, y, record ? (const char *)record+12 : STOCK_LABEL_EMPTY, highlighted == i);
            d05_ui_text(fb, 68, y, i == 2 ? "WORKING" :
                        i == d05_legacy_selected() ? STOCK_LABEL_SELECTED : STOCK_LABEL_SAVED, 9, highlighted != i);
        }
    }
}
