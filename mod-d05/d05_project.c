#include "stock_values.h"

#include "d05_codec.h"
#include "d05_map.h"
#include "d05_project.h"

#define LIVE_PROJECT ((uint8_t *)0x40958f68)

enum {
    KIT_STRIDE = 2400,
    KIT_BANK = 0xb95cea,
    ACTIVE_CHAIN = 0xc2db06,
    CHAIN_PATTERN_TABLE = 0xc2bf99,
    CHAIN_COUNT = 256,
    PATTERN_STRIDE = 94170,
    PATTERN_KIT = 0x2deb4,
    KIT_COUNT = 128,
    POOL_OFFSET = 0xc4bd4e,
    VOICE_SIZE = 338,
    PAYLOAD = 28,
    MARKER = 301,
    CRC = 305,
    TRAILER = 346,
};
#define LIVE_POOL (LIVE_PROJECT + POOL_OFFSET)
#define copy_bytes ((void (*)(void *, const void *, unsigned))0x40075ab8)
#define drive_raw_read ((uint8_t (*)(void *, uint8_t *, unsigned))0x400712ca)
#define drive_object ((void *(*)(void))0x4012c098)
#define drive_protected ((uint8_t (*)(void *, unsigned))0x4007053c)
#define drive_occupied ((uint8_t (*)(void *, unsigned))0x400705da)
#define drive_raw_write ((int (*)(void *, const uint8_t *, unsigned))0x40071ea8)
#define try_drive_lock ((uint8_t (*)(void *))0x40001cbe)
#define unlock_drive ((void (*)(void *))0x40001d4a)
#define SAVE_CODE __attribute__((section(".save.text"), noinline))
#define sound_context ((uint8_t *(*)(void))0x4012e890)
#define track_model ((void *(*)(void *))0x400a21f6)
#define current_track ((unsigned (*)(void *))0x400aab78)
#define browser_selection ((int (*)(const void *))0x40049560)
#define refresh_browser ((void (*)(void *))0x40049d26)
#define show_child ((uint8_t (*)(void *, const void *, unsigned))0x4005fcb8)
#define POOL_MODEL_OFFSET 0x1eea8
#define DRIVE_MODEL_OFFSET 8

_Static_assert(PAYLOAD + D05_PACKED_PAYLOAD_SIZE == MARKER, "D-05 payload size");
_Static_assert(8 + VOICE_SIZE == TRAILER && TRAILER + 4 == D05_SOUND_RECORD_SIZE,
               "Sound record framing");

static uint8_t drive_types[D05_DRIVE_SLOTS / 8];
volatile uint8_t d05_cv_browser_active, d05_sound_menu_active;
static struct {
    uint8_t filters[12];
    void *model;
    unsigned slot;
    uint8_t search_active;
} stock_browser_state;

unsigned d05_last_drive = 1, d05_last_slot;
static unsigned visited;
static uint8_t *cv_browser(void);
static void restore_stock_browser(uint8_t *browser);
static void select_slot(uint8_t *browser, unsigned slot);

int d05_current_kit_index(void)
{
    typedef uint32_t ProjectWord __attribute__((aligned(2)));
    volatile const ProjectWord *chain = (const void *)(LIVE_PROJECT + ACTIVE_CHAIN);
    unsigned index = *chain;
    if (index >= CHAIN_COUNT)
        return -1;
    unsigned pattern = LIVE_PROJECT[CHAIN_PATTERN_TABLE + index * 20];
    if (pattern >= 128)
        return -1;
    unsigned kit = LIVE_PROJECT[PATTERN_KIT + pattern * PATTERN_STRIDE];
    return kit < KIT_COUNT ? (int)kit : -1;
}

const char *d05_working_kit_name(unsigned *number)
{
    int kit = d05_current_kit_index();
    if (kit < 0)
        return 0;
    *number = (unsigned)kit + 1;
    return (const char *)(LIVE_PROJECT + KIT_BANK + (unsigned)kit * KIT_STRIDE);
}

static uint8_t *pool_voice(unsigned slot)
{
    return slot < D05_POOL_SLOTS ? LIVE_POOL + slot * VOICE_SIZE : 0;
}

static int is_pool_voice(const uint8_t *voice)
{
    uintptr_t offset = (uintptr_t)voice - (uintptr_t)LIVE_POOL;
    return offset < D05_POOL_SLOTS * VOICE_SIZE && offset % VOICE_SIZE == 0;
}

static uint32_t read_word(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | p[3];
}

static void write_word(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        p[i] = value >> (24 - i * 8);
}

static uint32_t record_crc(const uint8_t *body)
{
    uint32_t crc = 0xffffffffu;
    for (unsigned i = 0; i < D05_PACKED_PAYLOAD_SIZE; ++i) {
        crc ^= body[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

/* Stock modulation destination at wire byte 304 is constrained to 0–5.
   The marker's final byte is 33, outside the native voice domain. */
int d05_record_is_typed(const uint8_t *record)
{
    return record && read_word(record) == STOCK_RECORD_HEAD &&
        read_word(record + 4) == 6 && read_word(record + MARKER) == 0x44303521u &&
        read_word(record + TRAILER) == STOCK_RECORD_TAIL;
}

int d05_unpack_audition(uint8_t *patch, const uint8_t *record)
{
    const uint8_t *name = record + 12;
    if (!d05_record_is_typed(record) || record_crc(record + PAYLOAD) != read_word(record + CRC) ||
        !name[0] || name[15])
        return 0;
    for (unsigned i = 0; i < 15 && name[i]; ++i) {
        unsigned ch = name[i];
        if (!(ch == ' ' || ch == '-' || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')))
            return 0;
    }
    d05_compact_unpack(patch, record + PAYLOAD, (const char *)name);
    return 1;
}

int d05_record_refresh(uint8_t *record, const uint8_t *patch, const char *name)
{
    if (!d05_compact_pack(record + PAYLOAD, patch))
        return 0;
    write_word(record, STOCK_RECORD_HEAD);
    write_word(record + 4, 6);
    for (unsigned i = 0, end = 0; i < 16; ++i) {
        end = end || i == 15 || !name[i];
        record[12+i] = end ? 0 : name[i];
    }
    write_word(record + MARKER, 0x44303521u);
    write_word(record + CRC, record_crc(record + PAYLOAD));
    write_word(record + TRAILER, STOCK_RECORD_TAIL);
    return 1;
}

static int voice_is_typed(const uint8_t *voice)
{
    return voice && read_word(voice + MARKER - 8) == 0x44303521u;
}

int d05_pool_is_typed(unsigned slot)
{
    return voice_is_typed(pool_voice(slot));
}

uint8_t stock_voice_reader(uint8_t *voice, const uint8_t *record);
uint8_t stock_voice_writer(uint8_t *record, const uint8_t *voice);

uint8_t d05_voice_reader(uint8_t *voice, const uint8_t *record)
{
    if (!d05_record_is_typed(record))
        return stock_voice_reader(voice, record);
    if (!is_pool_voice(voice))
        return 0;
    /* Keep a corrupt typed record occupied and retain its bytes for copying
       and repair. The CRC is checked before exposing any patch data. */
    copy_bytes(voice, record + 8, VOICE_SIZE);
    return 1;
}

uint8_t d05_voice_writer(uint8_t *record, const uint8_t *voice)
{
    if (!is_pool_voice(voice) || !voice_is_typed(voice))
        return stock_voice_writer(record, voice);
    if (!record)
        return 0;
    write_word(record, STOCK_RECORD_HEAD);
    write_word(record + 4, 6);
    copy_bytes(record + 8, voice, VOICE_SIZE);
    write_word(record + TRAILER, STOCK_RECORD_TAIL);
    return 1;
}

void d05_drive_index_type(unsigned slot, const uint8_t *record)
{
    if (slot >= D05_DRIVE_SLOTS)
        return;
    uint8_t mask = 1u << (slot & 7);
    if (record && d05_record_is_typed(record))
        drive_types[slot >> 3] |= mask;
    else
        drive_types[slot >> 3] &= ~mask;
}

static int drive_is_typed(unsigned slot)
{
    return slot < D05_DRIVE_SLOTS && (drive_types[slot >> 3] & (1u << (slot & 7)));
}

static void *active_model(const void *browser)
{
    return *(void *const *)((const uint8_t *)browser + 2040);
}

static int model_is_typed(const void *browser, unsigned slot)
{
    return active_model(browser) == *(void *const *)((const uint8_t *)browser + 2032) ?
        drive_is_typed(slot) : d05_pool_is_typed(slot);
}

static uint32_t model_tags(const void *browser, unsigned slot)
{
    void *model = active_model(browser);
    const uintptr_t *methods = *(const uintptr_t *const *)model;
    return ((uint32_t (*)(void *, unsigned))methods[48 / 4])(model, slot);
}

static const char *const *const stock_tag_labels = (void *)0x40958a60;
const char d05_tag[] = "D05";

static unsigned first_tag(uint32_t tags)
{
    unsigned index = 0;
    while (!(tags & 1)) {
        tags >>= 1;
        ++index;
    }
    return index;
}

int d05_card_tags(const void *browser, unsigned slot, void *graphics, int right)
{
    if (d05_cv_browser_active || current_track(track_model(sound_context())) == D05_CV)
        ((void (*)(void *, const void *, int, int, int, const void *, const char *))
            0x40058d8c)(graphics, (void *)0x40839c74, 32, 19, 3,
                        (void *)0x4019b645, d05_tag);
    if (!model_is_typed(browser, slot))
        return 0;
    uint32_t tags = model_tags(browser, slot);
    const char *labels[3] = {d05_tag};
    unsigned count = 1;
    while (tags && count < 3) {
        unsigned index = first_tag(tags);
        labels[count++] = stock_tag_labels[index];
        tags &= tags - 1;
    }
    for (unsigned i = 0; i < count; ++i)
        ((void (*)(void *, const void *, int, int, int, const void *, const char *))
            0x40058d8c)(graphics, (void *)0x40839c74, right - 20 * (count - i),
                        19, 4, (void *)0x4019b645, labels[i]);
    return 1;
}

static void compact_tag(void *graphics, int right, int y, const char *label)
{
    ((void (*)(void *, const void *, int, int, int))0x4005912c)
        (graphics, (void *)0x415c9ee8, right - 28, y - 1, 0);
    ((void (*)(void *, const void *, int, int, int, int, const void *, const void *,
               const char *))0x40058f98)
        (graphics, (void *)0x401e10e8, right - 9, y, 2, 1,
         (void *)0x401b895c, (void *)0x4019b645, label);
}

int d05_compact_tags(const void *browser, unsigned slot, void *graphics, int right, int y)
{
    if (!model_is_typed(browser, slot))
        return 0;
    uint32_t tags = model_tags(browser, slot);
    if (tags)
        compact_tag(graphics, right, y, stock_tag_labels[first_tag(tags)]);
    compact_tag(graphics, right - (tags ? 21 : 0), y, d05_tag);
    return 1;
}

/* Native copy runs after its own slot selection and overwrite confirmation. */
int stock_sound_copy(void *source, unsigned from, void *destination, unsigned to);
int stock_pool_store(void *pool, const uint8_t *voice, unsigned slot);

int d05_native_pool_store(void *pool, const uint8_t *voice, unsigned slot)
{
    if (d05_pool_is_typed(slot) && pool == sound_context() + POOL_MODEL_OFFSET - 44)
        return 2; /* Preserve existing typed records. */
    return stock_pool_store(pool, voice, slot);
}

const char *d05_library_slot_name(unsigned drive, unsigned slot)
{
    if (drive) {
        uint8_t *object = drive_object();
        return object && slot < D05_DRIVE_SLOTS && drive_occupied(object, slot) ?
            (const char *)object + 3092 + 32 * slot : 0;
    }
    const uint8_t *voice = pool_voice(slot);
    return voice && (voice[4] || voice_is_typed(voice)) ? (const char *)voice + 4 : 0;
}

int d05_drive_slot_writable(unsigned slot)
{
    void *drive = drive_object();
    return drive && slot < D05_DRIVE_SLOTS && !drive_protected(drive, slot);
}

int SAVE_CODE d05_store_working_sound(unsigned drive, unsigned slot, int confirmed, const char *name)
{
    uint8_t record[D05_SOUND_RECORD_SIZE];
    if (slot >= (drive ? D05_DRIVE_SLOTS : D05_POOL_SLOTS) ||
        !d05_capture_working_record(record, name))
        return 0;
    if (!drive) {
        /* The native entry protects typed Sounds from normal synth saves.
           This typed writer has its own explicit overwrite confirmation. */
        return (confirmed || !d05_library_slot_name(0, slot)) &&
            stock_pool_store(sound_context() + POOL_MODEL_OFFSET - 44, record + 8, slot) == 0;
    }

    uint8_t *object = drive_object();
    if (!object || !try_drive_lock(object + 0x24e78))
        return 0;
    int saved = !drive_protected(object, slot) &&
        (confirmed || !drive_occupied(object, slot)) &&
        drive_raw_write(object, record, slot) == 0;
    unlock_drive(object + 0x24e78);
    return saved;
}

static int stored_sound_is_typed(const void *model, unsigned slot)
{
    if (model == sound_context() + POOL_MODEL_OFFSET)
        return d05_pool_is_typed(slot);
    return model == (uint8_t *)drive_object() + DRIVE_MODEL_OFFSET && drive_is_typed(slot);
}

int d05_native_sound_copy(void *source, unsigned from, void *destination, unsigned to)
{
    if (stored_sound_is_typed(source, from) || stored_sound_is_typed(destination, to))
        return 0;
    return stock_sound_copy(source, from, destination, to);
}

int d05_browser_load_blocked(const void *browser)
{
    unsigned track = current_track(track_model(sound_context()));
    return track >= D05_FX || stored_sound_is_typed(active_model(browser), browser_selection(browser));
}

uint8_t stock_project_reader(void *live, const uint8_t *project, void *progress);
void stock_project_reset(void *live);
void d05_working_project_changed(void);

uint8_t d05_project_reader(void *live, const uint8_t *project, void *progress)
{
    if (live == LIVE_PROJECT && (uintptr_t)project != 0x20000104)
        d05_resume_project_begin();
    uint8_t result = stock_project_reader(live, project, progress);
    if (result && live == LIVE_PROJECT) {
        d05_working_project_changed();
        d05_kits_project_read(project);
        int slot = d05_current_kit_index();
        if (slot >= 0)
            d05_kit_apply(slot, 0);
    }
    return result;
}

void d05_project_reset(void *live)
{
    if (live == LIVE_PROJECT)
        d05_resume_project_begin();
    stock_project_reset(live);
    if (live == LIVE_PROJECT) {
        d05_kits_reset();
        d05_working_project_changed();
    }
}

/* +2026 is padding between the stock filter flags and the sort mode. */
int d05_filter_excludes(const void *browser, unsigned slot)
{
    const uint8_t *state = browser;
    if ((state[2026] || (d05_cv_browser_active && browser == cv_browser())) &&
        !model_is_typed(browser, slot))
        return 1;
    if (active_model(browser) == *(void *const *)(state + 2032))
        return 0; /* The native Drive loop still applies the editable tags. */

    uint32_t required = *(const uint32_t *)(state + 2020);
    if (!required && !state[2024])
        return 0;
    if (slot >= D05_POOL_SLOTS || !pool_voice(slot)[4])
        return 1;
    uint32_t tags = model_tags(browser, slot);
    if (state[2024] && !tags)
        return 0;
    return !required || (tags & required) != required;
}

/* The stock double-TRK action pushes the shared Browser from the track view. */
#define track_view (*(uint8_t *const volatile *)0x415cba68)

static void *native_view_at(unsigned offset)
{
    const uint8_t *view = track_view;
    if (!view)
        return 0;
    const uint8_t *host = *(const uint8_t *const *)(view + 44);
    if (!host)
        return 0;
    const uint8_t *current = *(const uint8_t *const *)(host + offset);
    return current && current != host + 20 ? *(void *const *)(current + 8) : 0;
}

static void *top_view(void)
{
    return native_view_at(28);
}

int d05_track_view(void)
{
    return track_view && top_view() == track_view;
}

int d05_editor_view(void)
{
    return d05_track_view();
}

/* Stock timed dialogs sit above the editor in the paint list even when the
   main track view still owns keyboard input. Let the native compositor draw
   them until the stock host removes them. */
int d05_editor_draws(void)
{
    if (!d05_editor_view())
        return 0;
    const uintptr_t *front = native_view_at(24);
    return !front || *front != 0x4017a9b8;
}

int d05_cv_sound_view(void)
{
    return d05_cv_browser_active || d05_sound_menu_active;
}

int d05_update_cv_browser(void)
{
    if (d05_cv_browser_active && d05_track_view()) {
        uint8_t *browser = cv_browser();
        d05_last_drive = active_model(browser) == *(void **)(browser + 2032);
        unsigned slot = browser_selection(browser);
        d05_last_slot = model_is_typed(browser, slot) ? slot : 0;
        visited = 1;
        d05_cv_browser_active = 0;
        restore_stock_browser(cv_browser());
    }
    return d05_cv_sound_view();
}

uint16_t d05_drive_typed_banks(void)
{
    uint16_t result = 0;
    for (unsigned bank = 0; bank < 16; ++bank) {
        for (unsigned byte = 0; byte < 32; ++byte) {
            if (drive_types[bank * 32 + byte]) {
                result |= 1u << bank;
                break;
            }
        }
    }
    return result;
}

static uint8_t *cv_browser(void)
{
    return *(uint8_t **)(track_view + 128) - 56;
}

int d05_cv_browser_visible(void)
{
    return d05_cv_browser_active && track_view &&
        top_view() == *(void **)(track_view + 128);
}

int d05_browser_load_working(uint8_t *browser)
{
    if (!d05_cv_browser_visible() || browser != cv_browser() || !d05_working_ready())
        return 0;
    unsigned slot = browser_selection(browser);
    if (!model_is_typed(browser, slot))
        return 0;

    uint8_t record[D05_DRIVE_READ_SIZE];
    if (active_model(browser) == *(void **)(browser + 2032)) {
        if (!drive_raw_read(drive_object(), record, slot))
            return 0;
    } else if (!d05_voice_writer(record, pool_voice(slot))) {
        return 0;
    }

    if (!d05_kit_set_working(record))
        return 0;
    d05_resume_selected();
    return 1;
}

/* The native Browser object is shared. Restore the regular track's view
   before its next open so the quick D-05 filter cannot leak into TRK1–4. */
static void restore_stock_browser(uint8_t *browser)
{
    copy_bytes(browser + 2020, stock_browser_state.filters, sizeof stock_browser_state.filters);
    *(void **)(browser + 2040) = stock_browser_state.model;
    browser[2052] = stock_browser_state.search_active;
    refresh_browser(browser);

    select_slot(browser, stock_browser_state.slot);
}

static void select_slot(uint8_t *browser, unsigned slot)
{
    unsigned limit = active_model(browser) == *(void **)(browser + 2032) ?
        D05_DRIVE_SLOTS : D05_POOL_SLOTS;
    if (slot < limit) {
        int row = ((const int *)(browser + 18448))[slot];
        if (row >= 0) {
            const uintptr_t *methods = *(const uintptr_t **)browser;
            ((void (*)(void *, int, int))methods[7])(browser, row, 1);
        }
    }
}

int active_drive_browser(void)
{
    if (!d05_cv_browser_visible())
        return 0;
    uint8_t *browser = cv_browser();
    return active_model(browser) == *(void **)(browser + 2032);
}

int d05_drive_focus(void)
{
    return active_drive_browser() && ((unsigned (*)(unsigned))0x40062872)(0x84);
}

void d05_select_bank(unsigned bank)
{
    uint8_t *browser = cv_browser();
    for (unsigned slot = bank * 256; slot < (bank + 1) * 256; ++slot) {
        if (drive_is_typed(slot) && ((int *)(browser + 18448))[slot] >= 0) {
            select_slot(browser, slot);
            break;
        }
    }
}

void d05_open_cv_browser(void)
{
    uint8_t *view = track_view;
    uint8_t *browser = cv_browser();
    copy_bytes(stock_browser_state.filters, browser + 2020, sizeof stock_browser_state.filters);
    stock_browser_state.model = active_model(browser);
    stock_browser_state.slot = browser_selection(browser);
    stock_browser_state.search_active = browser[2052];
    *(uint32_t *)(browser + 2020) = 0;
    browser[2024] = 0;
    browser[2026] = 1;
    browser[2052] = 0;
    if (visited)
        *(void **)(browser + 2040) = *(void **)(browser + (d05_last_drive ? 2032 : 2036));
    refresh_browser(browser);
    d05_cv_browser_active = show_child(view, view + 128, 1);
    if (!d05_cv_browser_active)
        restore_stock_browser(browser);
    else if (visited && model_is_typed(browser, d05_last_slot))
        select_slot(browser, d05_last_slot);
}
