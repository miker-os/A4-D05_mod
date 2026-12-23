#include <stdint.h>

#include "d05_init.h"
#include "d05_map.h"
#include "d05_panel.h"
#include "d05_project.h"

volatile uint8_t d05_active, d05_track, d05_subpage, d05_ready;
volatile uint8_t d05_storage_status;
volatile uint8_t d05_env_knobs;
volatile uint8_t d05_edit_slot, d05_edit_value, d05_edit_targets;
volatile uint8_t d05_edit_group;
volatile uint32_t d05_patch_revision;
uint8_t d05_patch[D05_PATCH_SIZE];
void d05_led_tick(void);

static uint8_t send_gap, edit_ticks;
static uint8_t staging[D05_PATCH_SIZE];
static uint8_t dirty[D05_PATCH_SIZE / 8];

#define send_sysex ((int (*)(const uint8_t *, int, void *, int))0x40066c68)
#define send_short_midi ((void (*)(int, const uint8_t *))0x400668b0)
#define send_din ((void (*)(unsigned, const uint8_t *))0x400028c6)
#define din_dma_active (*(volatile const uint32_t *)0x40441480)
#define din_pending_bytes (*(volatile const uint32_t *)0x4044149c)
#define din_uart_status (*(volatile const uint8_t *)0xec074004)
/* Track 6 in the six-byte channel map consumed by the stock MIDI task. */
#define cv_midi_channel (*(volatile const uint8_t *)0x4090d6ed)
/* The same active-slot Receive Notes setting used by the stock DIN handlers. */
#define midi_global_slot (*(volatile const uint32_t *)0x415af896)
#define receive_notes (*(volatile const uint32_t *)(0x415afa7a + 2480 * midi_global_slot))

enum { PIANO_KEYS = 13, KEY_RELEASED = 0, KEY_CONSUMED, KEY_PLAYING, KEY_ARP };
static struct {
    uint8_t state, note, channel;
} piano[PIANO_KEYS];
volatile uint8_t d05_arp_held, d05_live_arp_velocity;

/* Stock panel source 128 enters the live voice engine, including the
   live recorder, without queuing a duplicate track MIDI message. */
#define stock_panel_note_on ((void (*)(unsigned, unsigned, unsigned, unsigned, unsigned, int))0x40064f1c)
#define stock_panel_note_off ((void (*)(unsigned, unsigned, unsigned))0x40064c4e)
#define stock_pattern_index ((unsigned (*)(void))0x400779b6)
#define PANEL_CODE __attribute__((section(".panel.text"), noinline))

enum { EXTERNAL_HELD = 0x100, EXTERNAL_PLAYING = 0x200, DIN_TRACK_ROUTE = 0x08, DIN_AUTO_ROUTE = 0x10 };
/* Low nibble is the incoming channel. The next nibble is the output channel. */
static volatile uint16_t external_note[128];

/* Stock key event created by 0x400598c8. Keep the press for a solo tap. */
typedef struct {
    uint32_t header[3], key, flags, repeat;
} KeyEvent;

#define stock_key ((void (*)(void *, KeyEvent *))0x40095f88)
static KeyEvent bank_press;
static uint8_t bank_down, bank_used, consumed_tracks;

enum {
    TRACK_KEY = 0x20, CV_KEY = TRACK_KEY + D05_CV,
    KEY_DOWN = 1, KEY_FUNC = 2, KEY_DOUBLE = 4, KEY_REPEAT = 8, KEY_UP = 16,
    HOLD_TICKS = 67, /* 500 ms rounded up to native 7.5 ms panel ticks. */
};
enum { CV_IDLE, CV_DOWN, CV_SECOND_DOWN, CV_WAITING, CV_HANDLED, CV_TRANSPOSE };
#define panel_ticks (*(volatile const uint32_t *)0x42600a60)
#define stock_tap_ticks (*(volatile const uint32_t *)0x401ebae8)
#define panel_func_held (*(volatile const uint32_t *)0x408c2900)
#define stock_copy ((void (*)(void *, const void *, unsigned))0x40075ab8)
#define stock_context ((void *(*)(void))0x4012e890)
#define track_model ((void *(*)(void *))0x400a21f6)
#define current_track ((unsigned (*)(void *))0x400aab78)

static KeyEvent cv_event, trk_event;
static void *cv_view, *trk_view;
static unsigned cv_start, trk_start;
static uint8_t cv_state, editor_origin, editor_tracks_down, held_editor_key;
static uint8_t partial_page, partial_env_knobs, consumed_arrows, transpose_override;
static uint8_t sound_menu_track;
static unsigned sound_menu_started;
static KeyEvent sound_menu_event;
static void *sound_menu_view;
extern volatile uint8_t d05_sound_menu_active;
enum { SOUND_MENU_WAITING = 1, SOUND_MENU_VISIBLE };

#define stock_pattern ((void *(*)(void *))0x400a2f82)
#define stock_pattern_track ((void *(*)(void *, unsigned))0x4009ef74)
#define stock_octave ((int8_t (*)(void *))0x400b1526)
#define stock_set_octave ((void (*)(void *, int))0x400b1556)
#define stock_key_held ((unsigned (*)(unsigned))0x40062872)

int d05_piano_octave(void *track)
{
    if (d05_active)
        track = stock_pattern_track(stock_pattern(stock_context()), D05_CV);
    return stock_octave(track);
}

int PANEL_CODE d05_led_octave(void *stock_track)
{
    if (d05_active || current_track(track_model(stock_context())) == D05_CV)
        stock_track = stock_pattern_track(stock_pattern(stock_context()), D05_CV);
    return stock_octave(stock_track);
}

static unsigned held_a4_tracks(void)
{
    unsigned tracks = 0;
    for (unsigned track = 0; track < D05_CV; ++track)
        if (stock_key_held(TRACK_KEY+track))
            tracks |= 1u << track;
    return tracks;
}

/* Called only by the two native transpose arrow branches. A CV chord
   borrows this mask for one dispatch, independent of the UI's held mask. */
unsigned PANEL_CODE d05_transpose_tracks(void *status)
{
    (void)status;
    return transpose_override ? transpose_override : held_a4_tracks();
}

static int PANEL_CODE d05_arrow(void *view, KeyEvent *event)
{
    unsigned key = event->key, flags = event->flags;
    unsigned arrow = 1u << (key-0x42);
    if (flags & KEY_UP) {
        unsigned handled = consumed_arrows & arrow;
        consumed_arrows &= ~arrow;
        return handled != 0;
    }
    if (consumed_arrows & arrow)
        return 1;
    if ((flags & (KEY_DOWN | KEY_FUNC | KEY_REPEAT)) != KEY_DOWN || !d05_track_view())
        return 0;

    unsigned tracks = held_a4_tracks();
    if (tracks) {
        if (!d05_active)
            return 0; /* Synth and FX chords stay on native dispatch. */
        held_editor_key = 0;
    } else if (stock_key_held(CV_KEY) &&
               (cv_state == CV_DOWN || cv_state == CV_SECOND_DOWN || cv_state == CV_TRANSPOSE)) {
        cv_state = CV_TRANSPOSE;
        tracks = 1u << D05_CV;
    }

    if (tracks) {
        transpose_override = tracks;
        stock_key(view, event);
        transpose_override = 0;
    } else {
        if (!d05_active && current_track(track_model(stock_context())) != D05_CV)
            return 0;
        void *track = stock_pattern_track(stock_pattern(stock_context()), D05_CV);
        int delta = key == 0x42 ? 1 : -1;
        stock_set_octave(track, stock_octave(track)+delta);
    }
    consumed_arrows |= arrow;
    return 1;
}

static unsigned elapsed_panel_ticks(unsigned since)
{
    /* Stock subtracts 4096 from the clock and previous press together. */
    return (panel_ticks - since) & 4095u;
}

static void stock_select_track(void *view, const KeyEvent *source, unsigned track)
{
    if (current_track(track_model(stock_context())) == track)
        return;
    KeyEvent event;
    stock_copy(&event, source, sizeof event);
    event.key = TRACK_KEY + track;
    event.flags = KEY_DOWN;
    stock_key(view, &event);
    event.flags = KEY_UP;
    stock_key(view, &event);
}

enum {
    RECALL_DT1_DATA = 256,
    RECALL_FRAME_GAP = 8,
    RECALL_EDIT_GAP = 6,
};
static unsigned recall_offset;
static uint8_t recall_active, recall_gap;

enum {
    USB_AUDITION_VERSION = 1, USB_AUDITION_LOAD = 1, USB_AUDITION_REPLY = 2,
    USB_AUDITION_FORWARD = 3,
    USB_APPLIED = 0, USB_INVALID, USB_NO_KIT, USB_BUSY,
    USB_ROUTE = 2, USB_AUTO_ROUTE = 4,
    USB_RECORD_START = 9,
    USB_LOAD_SIZE = USB_RECORD_START + D05_SOUND_RECORD_SIZE / 7 * 8 + 2,
};
_Static_assert(D05_SOUND_RECORD_SIZE % 7 == 0, "USB Sound uses full seven-byte groups");

/* The MIDI task fills the mailbox. The panel service owns the working patch
   and publishes it only after validation on that task. */
static struct {
    uint8_t record[D05_SOUND_RECORD_SIZE];
    uint8_t token_hi, token_lo, forward;
    unsigned kit, project_generation;
} usb_audition;
static volatile uint8_t usb_audition_pending;
static volatile unsigned project_generation;
static uint8_t working_name_valid;
static char audition_name[16];

static void queue_edit(unsigned address, unsigned value)
{
    d05_patch[address] = value;
    ++d05_patch_revision;
    d05_resume_edit();
    dirty[address >> 3] |= 1u << (address & 7);
}

static void send_voice_midi(unsigned status, unsigned data1, unsigned data2)
{
    const uint8_t message[3] = {status, data1, data2};
    send_short_midi(sizeof message, message);
}

static int PANEL_CODE piano_arp_enabled(void)
{
    unsigned pattern = stock_pattern_index();
    return pattern < 128 && *(volatile const uint8_t *)(0x409713d2 + 94170 * pattern);
}

int PANEL_CODE d05_piano_on(void *view, unsigned key, unsigned note, unsigned velocity)
{
    (void)view;
    if (key >= PIANO_KEYS ||
        (!d05_active && current_track(track_model(stock_context())) != D05_CV))
        return 0;
    if (piano[key].state != KEY_RELEASED)
        return 1;

    unsigned channel = cv_midi_channel;
    piano[key].state = KEY_CONSUMED;
    if (channel < 16 && note < 128 && velocity > 0 && velocity < 128) {
        piano[key].note = note;
        piano[key].channel = channel;
        if (piano_arp_enabled()) {
            piano[key].state = KEY_ARP;
            d05_live_arp_velocity = velocity;
            ++d05_arp_held;
            stock_panel_note_on(D05_CV, note, velocity, 128, 0, -1);
        } else {
            piano[key].state = KEY_PLAYING;
            stock_panel_note_on(D05_CV, note, velocity, 128, 0, -1);
            send_voice_midi(0x90 | channel, note, velocity);
        }
    }
    return 1;
}

static void PANEL_CODE release_piano_note(unsigned key)
{
    if (piano[key].state == KEY_ARP) {
        piano[key].state = KEY_CONSUMED;
        --d05_arp_held;
        stock_panel_note_off(D05_CV, piano[key].note, 128);
    } else if (piano[key].state == KEY_PLAYING) {
        piano[key].state = KEY_CONSUMED;
        stock_panel_note_off(D05_CV, piano[key].note, 128);
        send_voice_midi(0x80 | piano[key].channel, piano[key].note, 0);
    }
}

int PANEL_CODE d05_piano_off(void *view, unsigned key)
{
    (void)view;
    if (key >= PIANO_KEYS || piano[key].state == KEY_RELEASED)
        return 0;
    release_piano_note(key);
    piano[key].state = KEY_RELEASED;
    return 1;
}

static void release_external_note(unsigned note, unsigned velocity)
{
    unsigned held = external_note[note];
    if (!(held & EXTERNAL_PLAYING))
        return;
    external_note[note] = held & ~EXTERNAL_PLAYING;
    stock_panel_note_off(D05_CV, note, 128);
    send_voice_midi(0x80 | ((held >> 4) & 15), note, velocity);
}

static int external_auto_note(const uint8_t *message, unsigned route)
{
    unsigned status = message[0] >> 4;
    unsigned input = message[0] & 15;
    unsigned note = message[1];
    unsigned velocity = message[2];
    unsigned held = external_note[note];
    int owned = (held & EXTERNAL_HELD) && (held & 15) == input;

    if (status == 8 || (status == 9 && velocity == 0)) {
        if (!owned)
            return 0;
        release_external_note(note, velocity);
        external_note[note] = 0;
        return 1;
    }
    if (status != 9)
        return 0;
    if (!d05_active || route != DIN_AUTO_ROUTE || !receive_notes) {
        if (owned && !(held & EXTERNAL_PLAYING))
            external_note[note] = 0;
        return 0;
    }

    unsigned channel = cv_midi_channel;
    if ((held & EXTERNAL_PLAYING) && ((held >> 4) & 15) != channel)
        release_external_note(note, 0);
    if (channel < 16) {
        stock_panel_note_on(D05_CV, note, velocity, 128, 0, -1);
        send_voice_midi(0x90 | channel, note, velocity);
        external_note[note] = EXTERNAL_HELD | EXTERNAL_PLAYING | (channel << 4) | input;
        if (!d05_active)
            release_external_note(note, 0);
    } else {
        external_note[note] = EXTERNAL_HELD | input;
    }
    return 1;
}

int d05_external_midi(const uint8_t *message, unsigned length, unsigned route)
{
    if (length != 3 || message[1] >= 128 || message[2] >= 128)
        return 0;

    unsigned status = message[0] & 0xf0;
    unsigned channel = cv_midi_channel;
    int dedicated_cv = route == DIN_TRACK_ROUTE && (message[0] & 15) == channel;

    if (status == 0x80 || status == 0x90) {
        if (!dedicated_cv)
            return external_auto_note(message, route);
        if (receive_notes) {
            if (status == 0x90 && message[2])
                stock_panel_note_on(D05_CV, message[1], message[2], 128, 0, -1);
            else
                stock_panel_note_off(D05_CV, message[1], 128);
            send_voice_midi(status | channel, message[1], message[2]);
        }
        return 1;
    }

    if (status != 0xe0 && !(status == 0xb0 && message[1] == 1))
        return 0;
    if (channel >= 16)
        return 0;
    if (!dedicated_cv && (route != DIN_AUTO_ROUTE ||
            (!d05_active && current_track(track_model(stock_context())) != D05_CV)))
        return 0;

    send_voice_midi(status | channel, message[1], message[2]);
    return 1;
}

static void reset_patch_edit(void)
{
    d05_edit_slot = 0;
    for (unsigned i = 0; i < sizeof dirty; ++i)
        dirty[i] = 0;
}

static void apply_patch_locally(const uint8_t *patch)
{
    stock_copy(d05_patch, patch, D05_PATCH_SIZE);
    ++d05_patch_revision;
    d05_ready = 1;
}

static void ensure_working_patch(void)
{
    if (!d05_ready)
        apply_patch_locally(d05_init_patch);
}

int d05_working_ready(void)
{
    return d05_ready && !recall_active;
}

void d05_kit_publish(const uint8_t *record);

void PANEL_CODE d05_kit_publish_init(void)
{
    working_name_valid = 0;
    reset_patch_edit();
    apply_patch_locally(d05_init_patch);
}

void d05_working_project_changed(void)
{
    ++project_generation;
    d05_kit_publish_init();
}

void PANEL_CODE d05_kit_publish(const uint8_t *record)
{
    if (!d05_unpack_audition(d05_patch, record))
        return;
    reset_patch_edit();
    for (unsigned i = 0; i < sizeof audition_name; ++i)
        audition_name[i] = record[12+i];
    working_name_valid = 1;
    ++d05_patch_revision;
    d05_edit_slot = 0;
    d05_ready = 1;
}

int d05_send_working_patch(void)
{
    if (!d05_working_ready())
        return 0;
    stock_copy(staging, d05_patch, D05_PATCH_SIZE);
    recall_offset = recall_gap = 0;
    recall_active = 1;
    d05_storage_status = D05_SENDING_PATCH;
    return 1;
}

void d05_clear_patch(void)
{
    if (recall_active)
        return;
    working_name_valid = 0;
    reset_patch_edit();
    apply_patch_locally(d05_init_patch);
    d05_resume_selected();
    d05_send_working_patch();
}

void d05_close_editor(void)
{
    if (!d05_active)
        return;
    d05_active = 0;
    held_editor_key = 0;
    if (cv_state == CV_DOWN || cv_state == CV_SECOND_DOWN)
        cv_state = CV_HANDLED;
    for (unsigned i = 0; i < PIANO_KEYS; ++i)
        release_piano_note(i);
    for (unsigned note = 0; note < 128; ++note)
        release_external_note(note, 0);
}

static void open_editor(void)
{
    editor_origin = current_track(track_model(stock_context()));
    d05_active = 1;
    d05_track = D05_UPPER_P1;
    d05_subpage = partial_page = D05_FILTER_PAGE;
    d05_env_knobs = partial_env_knobs = 0;
    d05_edit_slot = 0;
    ensure_working_patch();
}

static void exit_to_track(void *view, const KeyEvent *source, unsigned track)
{
    d05_close_editor();
    stock_select_track(view, source, track);
}

static void select_editor_track(unsigned track)
{
    if (track == d05_track)
        return;
    if (d05_track < D05_FX && track >= D05_FX) {
        partial_page = d05_subpage;
        partial_env_knobs = d05_env_knobs;
        d05_subpage = d05_env_knobs = 0;
    } else if (d05_track >= D05_FX && track < D05_FX) {
        d05_subpage = partial_page;
        d05_env_knobs = partial_env_knobs;
    } else if (d05_subpage >= d05_page_count(track)) {
        d05_subpage = 0;
    }
    d05_track = track;
    d05_edit_slot = track < D05_FX ? D05_PARTIAL_SELECTED : 0;
    edit_ticks = 45;
}

static int update_sound_view(void *view)
{
    if (d05_sound_menu_active) {
        if (!d05_track_view())
            d05_sound_menu_active = SOUND_MENU_VISIBLE;
        else if (d05_sound_menu_active == SOUND_MENU_VISIBLE ||
                 elapsed_panel_ticks(sound_menu_started) >= HOLD_TICKS) {
            d05_sound_menu_active = 0;
            stock_select_track(view, &sound_menu_event, sound_menu_track);
        }
    }
    return d05_update_cv_browser();
}

static void finish_cv_tap(void)
{
    cv_state = CV_IDLE;
    if (d05_active)
        select_editor_track(D05_CV);
}

static void cv_hold(void)
{
    cv_state = CV_HANDLED;
    if (d05_active)
        exit_to_track(cv_view, &cv_event, editor_origin);
    else if (d05_track_view())
        open_editor();
}

static int cv_gesture(void *view, const KeyEvent *event)
{
    unsigned flags = event->flags;
    if (flags & KEY_UP) {
        unsigned state = cv_state;
        if (state == CV_IDLE || state == CV_WAITING)
            return 0;
        cv_state = CV_IDLE;
        if (flags & KEY_FUNC)
            return 1;
        if ((state == CV_DOWN || state == CV_SECOND_DOWN) &&
            elapsed_panel_ticks(cv_start) >= HOLD_TICKS) {
            cv_hold();
            cv_state = CV_IDLE;
        } else if (state == CV_SECOND_DOWN) {
            if (d05_track_view())
                d05_open_cv_browser();
        } else if (state == CV_DOWN) {
            /* In track view the tap selects on release. Keep waiting only
               to recognize a second press. In Edit, defer the page change. */
            if (!d05_active && d05_track_view()) {
                ensure_working_patch();
                if (current_track(track_model(stock_context())) == D05_CV)
                    d05_show_status(d05_cv_name());
                else
                    stock_select_track(cv_view, &cv_event, D05_CV);
            }
            cv_state = CV_WAITING;
            if (elapsed_panel_ticks(cv_start) >= stock_tap_ticks)
                finish_cv_tap();
            return 1;
        }
        return 1;
    }

    if (!(flags & KEY_DOWN) || (flags & KEY_REPEAT))
        return cv_state != CV_IDLE;
    if (!d05_active && !d05_track_view())
        return 0;
    if (flags & KEY_FUNC) {
        cv_state = CV_HANDLED;
        return 1;
    }
    /* The scanner marks the second press using its own window. Wait for
       release so a held second press can still become a hold. */
    int second = cv_state == CV_WAITING && (flags & KEY_DOUBLE);
    if (cv_state == CV_WAITING && !second)
        finish_cv_tap();
    cv_state = second ? CV_SECOND_DOWN : CV_DOWN;
    cv_start = panel_ticks;
    stock_copy(&cv_event, event, sizeof cv_event);
    cv_view = view;
    return 1;
}

static void service_gestures(void)
{
    if (cv_state == CV_DOWN || cv_state == CV_SECOND_DOWN) {
        if (panel_func_held)
            cv_state = CV_HANDLED;
        else if (elapsed_panel_ticks(cv_start) >= HOLD_TICKS)
            cv_hold();
    } else if (cv_state == CV_WAITING && elapsed_panel_ticks(cv_start) >= stock_tap_ticks) {
        finish_cv_tap();
    }
    if (d05_active && held_editor_key && elapsed_panel_ticks(trk_start) >= HOLD_TICKS)
        exit_to_track(trk_view, &trk_event, held_editor_key - TRACK_KEY);
}

int PANEL_CODE d05_key(void *view, KeyEvent *event)
{
    const unsigned key = event->key;
    unsigned flags = event->flags;
    static unsigned page_tap, page_start;
    /* Tapping the current page cycles its variants. A hold inspects it. */
    if (key == page_tap && page_tap && (flags & KEY_UP)) {
        page_tap = 0;
        if (!d05_active || elapsed_panel_ticks(page_start) >= HOLD_TICKS)
            return 1;
        flags = KEY_DOWN;
    } else if (d05_active && key >= 0x30 && key <= 0x38 && (flags & KEY_DOWN) &&
               d05_track < D05_FX && d05_track_view() && !d05_panel_mode &&
               key == 0x30 + d05_page_led(d05_track, d05_subpage, d05_env_knobs) / 2) {
        if (!(flags & KEY_REPEAT)) {
            page_tap = key;
            page_start = panel_ticks;
        }
        return 1;
    }
    if (key == CV_KEY && (flags & KEY_UP) && cv_state == CV_TRANSPOSE) {
        cv_state = CV_IDLE;
        return 1;
    }
    if ((key == 0x42 || key == 0x43) && (flags & KEY_UP) && d05_arrow(view, event))
        return 1;
    update_sound_view(view);
    if (d05_panel_key(view, event))
        return 1;
    if (d05_cv_sound_view())
        return 0;
    if ((key == 0x42 || key == 0x43) && d05_arrow(view, event))
        return 1;
    if (key != CV_KEY && (flags & (KEY_DOWN | KEY_REPEAT)) == KEY_DOWN &&
        cv_state == CV_WAITING)
        finish_cv_tap();
    if (d05_active && (flags & KEY_DOWN) && !d05_editor_view())
        return 0;
    if (key == CV_KEY)
        return cv_gesture(view, event);

    if (key >= TRACK_KEY && key < CV_KEY) {
        unsigned bit = 1u << (key - TRACK_KEY);
        if (editor_tracks_down & bit) {
            if (flags & KEY_UP) {
                editor_tracks_down &= ~bit;
                if (held_editor_key == key) {
                    held_editor_key = 0;
                    if (d05_active && elapsed_panel_ticks(trk_start) >= HOLD_TICKS)
                        exit_to_track(view, event, key - TRACK_KEY);
                }
            }
            return 1;
        }
    }
    if (key == 0x60 && (d05_active || bank_down)) { /* BANK GROUP */
        if (flags & 1) {
            if (!bank_down) {
                for (unsigned i = 0; i < 3; ++i)
                    bank_press.header[i] = event->header[i];
                bank_press.key = key;
                bank_press.flags = flags;
                bank_press.repeat = event->repeat;
                bank_down = 1;
                bank_used = 0;
            }
            return 1;
        }
        if (bank_down) {
            bank_down = 0;
            if (bank_used)
                return 1;
            stock_key(view, &bank_press);
        }
        return 0;
    }
    if (key >= 0x20 && key < 0x20 + D05_FX) {
        unsigned track = key - 0x20, bit = 1u << track;
        if (consumed_tracks & bit) {
            if (!(flags & 1))
                consumed_tracks &= ~bit;
            return 1;
        }
        if (d05_active && bank_down && (flags & 1)) {
            d05_edit_group ^= bit;
            d05_edit_slot = 0;
            consumed_tracks |= bit;
            bank_used = 1;
            return 1;
        }
        if (d05_active && (flags & 3) == 3) { /* FUNC + TRK */
            if (d05_working_ready()) {
                unsigned address = d05_mute_address(track);
                queue_edit(address, d05_patch[address] ^ (1u << (track & 1)));
            }
            consumed_tracks |= bit;
            return 1;
        }
    }
    if (!d05_active || !(flags & KEY_DOWN))
        return 0;
    if (key >= TRACK_KEY && key < CV_KEY && !(flags & (KEY_FUNC | KEY_REPEAT))) {
        unsigned track = key - TRACK_KEY;
        editor_tracks_down |= 1u << track;
        held_editor_key = key;
        trk_start = panel_ticks;
        stock_copy(&trk_event, event, sizeof trk_event);
        trk_view = view;
        select_editor_track(track);
        return 1;
    }
    if (key == 0x12 && (flags & (KEY_FUNC | KEY_REPEAT)) == KEY_FUNC) {
        /* Use the native CV Sound menu with the editor paused underneath. */
        sound_menu_view = view;
        sound_menu_track = current_track(track_model(stock_context()));
        stock_copy(&sound_menu_event, event, sizeof sound_menu_event);
        stock_select_track(view, event, D05_CV);
        sound_menu_started = panel_ticks;
        d05_sound_menu_active = SOUND_MENU_WAITING;
        stock_key(view, (KeyEvent *)event);
        return 1;
    }
    if (key == 0x44) /* Editor-page YES has no patch-transfer action. */
        return d05_track_view();
    if ((flags & KEY_FUNC) && (key == 0x40 || key == 0x41))
        return 1; /* Former D-05 save and link shortcuts. */
    if (key == 0x45) {
        exit_to_track(view, event, editor_origin);
        return 1;
    }
    if (key >= 0x30 && key <= 0x38 && (flags & KEY_REPEAT))
        return 1;
    if (d05_track == D05_FX && !(flags & KEY_FUNC) && (key == 0x35 || key == 0x37)) {
        /* On FX, the physical FILTERS and ENV buttons are CHORUS and REVERB. */
        d05_subpage = key == 0x35 ? D05_CHR_PAGE : D05_REV_PAGE;
        d05_env_knobs = d05_edit_slot = 0;
        return 1;
    }
    if (d05_track < D05_FX && key >= 0x30 && key <= 0x38 &&
        key != 0x33 && key != 0x36 && key != 0x37) {
        unsigned position = key - 0x30;
        unsigned led = d05_page_led(d05_track, d05_subpage, d05_env_knobs);
        d05_subpage = d05_partial_page_for_position(position, led == 2 * position);
        d05_env_knobs = d05_edit_slot = 0;
        return 1;
    }
    if (key == 0x37 && d05_track < D05_FX) { /* ENV */
        d05_edit_slot = 0;
        d05_env_knobs = d05_subpage != D05_TVF_ENVELOPE_PAGE || !d05_env_knobs;
        d05_subpage = D05_TVF_ENVELOPE_PAGE;
        return 1;
    }
    if (key == 0x33 && d05_track < D05_FX) { /* OSC1 */
        d05_edit_slot = 0;
        d05_env_knobs = 0;
        switch (d05_subpage) {
        case D05_OSC1_PAGE:
            d05_subpage = D05_PENV_KNOBS_PAGE;
            break;
        case D05_PENV_KNOBS_PAGE:
            d05_subpage = D05_PENV_GRAPH_PAGE;
            break;
        default:
            d05_subpage = D05_OSC1_PAGE;
            break;
        }
        return 1;
    }
    if (key == 0x36 && d05_track <= D05_FX) { /* AMP */
        if (d05_track == D05_FX)
            d05_subpage = D05_EQ_PAGE;
        else
            d05_subpage = d05_subpage == D05_ENVA_KNOBS_PAGE ?
                          D05_TVA_ENVELOPE_PAGE : D05_ENVA_KNOBS_PAGE;
        d05_env_knobs = 0;
        d05_edit_slot = 0;
        return 1;
    }
    if (key == 0x42 || key == 0x43 || key == 0x40 || key == 0x41) {
        d05_env_knobs = 0;
        d05_edit_slot = 0;
        unsigned count = d05_page_count(d05_track);
        if (key == 0x42 || key == 0x41)
            d05_subpage = (d05_subpage + 1 == count) ? 0 : d05_subpage + 1;
        else
            d05_subpage = d05_subpage ? d05_subpage - 1 : count - 1;
        return 1;
    }
    return 0;
}

int d05_encoder(unsigned index, int delta, unsigned coarse)
{
    if (d05_panel_encoder(delta))
        return 1;
    if (d05_cv_sound_view() || index > D05_LEVEL_ENCODER || !d05_editor_view() ||
        (!d05_active && (index != D05_LEVEL_ENCODER ||
         current_track(track_model(stock_context())) != D05_CV)))
        return 0;
    if (!d05_working_ready())
        return 1;

    const D05Page *page = d05_page(d05_track, d05_subpage);
    int level = index == D05_LEVEL_ENCODER;
    if ((!level && index >= page->count) || !delta)
        return 1;

    const D05Param *param = level ? &d05_patch_volume : &page->params[index];
    if (!param->label[0])
        return 1;
    unsigned track = d05_track;
    unsigned address = d05_address(track, param);
    int is_mute = param->area == D05_TONE && param->offset == D05_TONE_MUTE_OFFSET;
    unsigned group = d05_edit_group;
    if (level || is_mute || (param->area != D05_PARTIAL && param->area != D05_TONE))
        group = 0;

    unsigned old = d05_patch[address];
    /* When the source is outside the group, successive nudges in the same
       turn build on the active edit value without modifying the source. */
    if (group && d05_edit_slot == index + 1)
        old = d05_edit_value;
    int steps = delta < -127 ? -127 : delta > 127 ? 127 : delta;
    int step_size = coarse ? d05_coarse_step(param) : 1;
    int value = (int)old + steps * step_size;
    if (value < 0)
        value = 0;
    if (value > param->max)
        value = param->max;
    if (d05_subpage == D05_PENV_KNOBS_PAGE && index == D05_PENV_SWITCH)
        value = delta > 0;
    if (is_mute) {
        unsigned bit = 1u << (track & 1);
        value = delta < 0 ? old & ~bit : old | bit;
    }
    d05_edit_value = value;
    d05_edit_targets = 0;
    d05_edit_slot = index + 1;
    edit_ticks = 45;
    if (!group) {
        switch (param->area) {
        case D05_PARTIAL: d05_edit_targets = 1u << track; break;
        case D05_TONE: d05_edit_targets = is_mute ? 1u << track : 3u << (track & ~1u); break;
        case D05_LOWER_TONE: d05_edit_targets = 0xc; break;
        case D05_UPPER_TONE: d05_edit_targets = 0x3; break;
        default: d05_edit_targets = 0xf; break;
        }
        if ((unsigned)value != old)
            queue_edit(address, value);
        if (!d05_active) {
            uint8_t *view = *(uint8_t **)0x415cba68;
            (*(volatile uint8_t **)(view + 44))[32] = 1;
        }
        return 1;
    }
    for (unsigned target = 0; target < D05_FX; ++target) {
        if (!(group & (1u << target)))
            continue;
        queue_edit(d05_address(target, param), value);
        unsigned scope = param->area == D05_TONE ? 3u << (target & ~1u) : 1u << target;
        d05_edit_targets |= scope;
        group &= ~scope;
    }
    return 1;
}

const char *d05_audition_name(void)
{
    return working_name_valid ? audition_name : 0;
}

static PANEL_CODE void usb_audition_ack(uint8_t token_hi, uint8_t token_lo, uint8_t status)
{
    uint8_t reply[] = {0xf0, 0x7d, 'D', '0', '5', USB_AUDITION_VERSION, USB_AUDITION_REPLY,
                       token_hi, token_lo, status, 0, 0xf7};
    reply[10] = -(USB_AUDITION_VERSION + USB_AUDITION_REPLY + token_hi + token_lo + status) & 127;
    send_sysex(reply, sizeof reply, 0, USB_ROUTE);
}

static PANEL_CODE int usb_audition_receive(const uint8_t *p, unsigned len)
{
    if (len < 10 || p[0] != 0xf0 || p[1] != 0x7d || p[2] != 'D' || p[3] != '0' ||
        p[4] != '5' || (p[6] != USB_AUDITION_LOAD && p[6] != USB_AUDITION_FORWARD) ||
        (p[7] | p[8]) & 0x80)
        return 0;
    unsigned sum = 0, high_bits = 0;
    if (len == USB_LOAD_SIZE)
        for (unsigned i = 5; i + 1 < USB_LOAD_SIZE; ++i) {
            sum += p[i];
            high_bits |= p[i];
        }
    if (len != USB_LOAD_SIZE || p[5] != USB_AUDITION_VERSION || p[len - 1] != 0xf7 ||
        (sum & 127) || (high_bits & 0x80)) {
        usb_audition_ack(p[7], p[8], USB_INVALID);
        return 1;
    }
    if (usb_audition_pending) {
        usb_audition_ack(p[7], p[8], USB_BUSY);
        return 1;
    }

    usb_audition.project_generation = project_generation;
    usb_audition.kit = 0;
    d05_working_kit_name(&usb_audition.kit);
    usb_audition.token_hi = p[7];
    usb_audition.token_lo = p[8];
    usb_audition.forward = p[6] == USB_AUDITION_FORWARD;
    p += USB_RECORD_START;
    for (unsigned i = 0; i < D05_SOUND_RECORD_SIZE; i += 7, p += 8)
        for (unsigned j = 0; j < 7; ++j)
            usb_audition.record[i + j] = p[j + 1] | (((p[0] >> j) & 1) << 7);
    usb_audition_pending = 1;
    return 1;
}

static PANEL_CODE void usb_audition_tick(void)
{
    unsigned kit = 0;
    d05_working_kit_name(&kit);
    if (!usb_audition_pending)
        return;

    unsigned busy = recall_active;
    for (unsigned i = 0; i < sizeof dirty; ++i)
        busy |= dirty[i];
    unsigned status;
    if (!kit || kit != usb_audition.kit || usb_audition.project_generation != project_generation)
        status = USB_NO_KIT;
    else if (busy)
        status = USB_BUSY;
    else if (!d05_kit_set_working(usb_audition.record))
        status = USB_INVALID;
    else {
        d05_resume_audition();
        status = USB_APPLIED;
        if (usb_audition.forward) {
            /* The panel task owns the Browser recall queue and staging buffer. */
            if (d05_send_working_patch())
                d05_show_status(audition_name);
            else
                status = USB_BUSY;
        }
    }
    uint8_t token_hi = usb_audition.token_hi, token_lo = usb_audition.token_lo;
    usb_audition_pending = 0;
    usb_audition_ack(token_hi, token_lo, status);
}

int d05_receive(const uint8_t *p, unsigned len, unsigned route)
{
    return (route == USB_ROUTE || route == USB_AUTO_ROUTE) && usb_audition_receive(p, len);
}

static void send_recall_frame(void)
{
    /* The GUI service runs every 15.15 ms. Start from an idle DIN sender.
       Leave 8 ticks for 266 wire bytes or 6 for 202, including Roland's
       >20 ms after EOX. Check that DMA and the UART have also drained. */
    if (recall_gap && --recall_gap)
        return;
    if (din_dma_active || din_pending_bytes || !(din_uart_status & 8))
        return;
    if (recall_offset == D05_PATCH_SIZE) {
        recall_active = 0;
        d05_storage_status = D05_STORAGE_NONE;
        return;
    }

    unsigned size = recall_offset ? D05_PATCH_SIZE - RECALL_DT1_DATA : RECALL_DT1_DATA;
    static const uint8_t header[] = {0xf0, 0x41, 0, 0x14, 0x12, 0};
    uint8_t frame[RECALL_DT1_DATA + 10];
    for (unsigned i = 0; i < sizeof header; ++i)
        frame[i] = header[i];
    frame[6] = recall_offset >> 7;
    frame[7] = recall_offset & 127;
    unsigned sum = frame[6] + frame[7];
    for (unsigned i = 0; i < size; ++i) {
        uint8_t value = staging[recall_offset + i];
        frame[8 + i] = value;
        sum += value;
    }
    frame[8 + size] = -sum & 127;
    frame[9 + size] = 0xf7;
    /* The stock DIN FIFO copies the entire frame before unmasking interrupts.
       Keep the DT1 intact if track 6 or the keyboard queues a note. */
    send_din(size + 10, frame);
    recall_gap = recall_offset ? RECALL_EDIT_GAP : RECALL_FRAME_GAP;
    recall_offset += size;
}

void d05_service(void)
{
    d05_panel_service();
    update_sound_view(sound_menu_view);
    service_gestures();
    d05_led_tick();
    if (edit_ticks && !--edit_ticks)
        d05_edit_slot = 0;
    d05_kit_tick();
    if (usb_audition_pending)
        usb_audition_tick();
    if (recall_active) {
        send_recall_frame();
        return;
    }
    if (send_gap) {
        --send_gap;
        return;
    }
    for (unsigned i = 0; i < D05_PATCH_SIZE; ++i) {
        unsigned mask = 1u << (i & 7);
        if (dirty[i >> 3] & mask) {
            uint8_t hi = i >> 7, lo = i & 127, value = d05_patch[i];
            uint8_t dt1[] = {0xf0, 0x41, 0, 0x14, 0x12, 0, hi, lo, value,
                             (-(hi + lo + value)) & 127, 0xf7};
            if (send_sysex(dt1, sizeof dt1, 0, 3)) {
                dirty[i >> 3] &= ~mask;
                send_gap = 1;
            }
            return;
        }
    }
}
