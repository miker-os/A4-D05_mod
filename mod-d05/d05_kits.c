#include "stock_values.h"

#include "d05_project.h"
#include "d05_map.h"

#define PANEL __attribute__((section(".panel.text")))
#define copy_bytes ((void (*)(void *, const void *, unsigned))0x40075ab8)
#define zero_bytes ((void (*)(void *, unsigned))0x400753f8)
#define read_sectors ((int (*)(void *, unsigned, unsigned, void *, void *))0x400707fc)
#define write_sectors ((int (*)(void *, unsigned, unsigned, const void *, void *, unsigned))0x4007184e)
#define drive_object ((void *(*)(void))0x4012c098)
#define drive_mode ((int (*)(void *))0x400708ec)
#define try_drive_lock ((uint8_t (*)(void *))0x40001cbe)
#define unlock_drive ((void (*)(void *))0x40001d4a)
#define protected_slot ((int (*)(void *, unsigned))0x40070c4c)
#define sector_crc ((uint32_t (*)(uint32_t, const void *, unsigned))0x4007ec0c)

enum {
    PROJECT_BYTES = 0x1f72d6, SECTOR = 512, LEGACY_SECTOR = 0xfc0,
    BANK_SECTOR = 0xfc3, BANK_BYTES = 49*SECTOR, JOURNAL_SECTOR = 0xff4,
    RECORD_START = SECTOR, WORKING = 0x5980, LEGACY = 0x5ade, LEGACY_BYTES = 1536,
    OWNER = 0x14, DRAFT_FLAGS = 0x15, ARCHIVE_FLAGS = 0x16, BINDING = 0x18,
    ENABLE = 0x38, PRESENT = 0x40, BODY_CRC = 0x48, DRAFT_CRC = 0x4c,
    LEGACY_CRC = 0x50, RECORD_CRC = 0x54, HEADER_CRC = 0x1fc,
    BANK_MAGIC = 0x44354b43, LEGACY_MAGIC = 0x44354b32, INTENT_MAGIC = 0x44354a31,
    INITIAL = 1, PAGES = 2,
    /* Keep the native panel task available between raw reads and hashes. */
    RETAINED_SLICE = 8*SECTOR,
};
_Static_assert(LEGACY+LEGACY_BYTES <= BANK_BYTES, "bank capacity");
_Static_assert(RETAINED_SLICE <= BANK_BYTES && RETAINED_SLICE % 64 == 0,
               "retained read buffer and SHA-256 alignment");

static uint8_t bank[SECTOR] __attribute__((aligned(16)));
static uint8_t journal[4*SECTOR] __attribute__((aligned(16)));
static uint8_t scratch[SECTOR] __attribute__((aligned(16)));
static uint8_t pages[2*SECTOR] __attribute__((aligned(16)));
static uint8_t scan[RETAINED_SLICE] __attribute__((aligned(16)));
static uint8_t archive[LEGACY_BYTES] __attribute__((aligned(16)));
static volatile unsigned activation;
static uint8_t working[D05_SOUND_RECORD_SIZE];
static uint8_t binding[32];
static uint8_t durable, blocked, retry_initial;
static void *home_drive;
static unsigned home_sector;
typedef struct {
    const uint8_t *image;
    void *drive;
    unsigned sector;
    uint8_t digest[32];
    uint32_t legacy_fingerprint;
} ProjectRead;
static ProjectRead project_reads[2];
static int applied_kit = -1;
static int retained_slot = -1;
static unsigned retained_offset, retained_revision;
static uint32_t retained_hash[8], retained_legacy;
static uint8_t reload_pending;

extern uint8_t d05_patch[];
extern volatile uint32_t d05_patch_revision;
void d05_sha256(uint8_t *, const uint8_t *, unsigned);
void d05_sha256_init(uint32_t *);
void d05_sha256_blocks(uint32_t *, const uint8_t *, unsigned);
void d05_sha256_finish(uint32_t *, uint8_t *, const uint8_t *, unsigned, unsigned);
void d05_kit_publish(const uint8_t *);
void d05_kit_publish_init(void);

static PANEL uint32_t word(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static PANEL void put_word(uint8_t *p, uint32_t n)
{
    for (unsigned i = 0; i < 4; ++i)
        p[i] = n >> (24 - i * 8);
}

static PANEL uint32_t crc32(const void *p, unsigned size)
{
    return sector_crc(0, p, size);
}

static PANEL int identical(const uint8_t *a, const uint8_t *b, unsigned size)
{
    while (size--)
        if (*a++ != *b++)
            return 0;
    return 1;
}

static PANEL int blank(const uint8_t *p, unsigned bytes)
{
    unsigned value = *p;
    if (value != 0 && value != 255)
        return 0;
    while (bytes--)
        if (*p++ != value)
            return 0;
    return 1;
}

static PANEL unsigned bit(unsigned offset, unsigned slot)
{
    return (bank[offset+(slot>>3)] >> (slot&7)) & 1;
}

static PANEL void set_bit(unsigned offset, unsigned slot, int value)
{
    uint8_t mask = 1u << (slot&7);
    uint8_t *p = bank+offset+(slot>>3);
    *p = (*p & ~mask) | (value ? mask : 0);
}

static PANEL unsigned record_offset(unsigned slot)
{
    return RECORD_START+slot*D05_SOUND_RECORD_SIZE;
}

static PANEL int valid_record(const uint8_t *record)
{
    uint8_t patch[D05_PATCH_SIZE];
    return d05_unpack_audition(patch, record);
}

/* Disposable CS1 tail slot. The native project ends at 0x201f73da.
   Stock initialization may clear this entire range. */
#define RESUME_BASE 0x201f7400u
#define resume_cs1 ((uint8_t *)RESUME_BASE)
#define resume_word(offset) (*(volatile uint32_t *)(RESUME_BASE+(offset)))
#define resume_marker resume_word(0)
#define resume_project ((const uint8_t *)0x20000104)
#define resume_session ((volatile uint32_t *)(RESUME_BASE+RESUME_BYTES))
#define resume_project_slot (*(const volatile uint8_t *)0x20000051)
enum {
    RESUME_MAGIC = 0x44355243, RESUME_VERSION = 2, RESUME_BYTES = 384,
    SESSION_BYTES = 8,
    RESUME_RECORD = 16, RESUME_CRC = 380,
};
_Static_assert(RESUME_RECORD+D05_SOUND_RECORD_SIZE <= RESUME_CRC, "resume record fits");
_Static_assert(RESUME_BASE >= 0x20000104u+PROJECT_BYTES &&
               RESUME_BASE+RESUME_BYTES+SESSION_BYTES <= 0x20200000u, "resume block fits the CS1 tail");
static uint8_t resume_dirty, resume_volatile;
static volatile uint32_t resume_epoch;

void PANEL d05_resume_discard(void)
{
    ++resume_epoch;
    resume_dirty = resume_volatile = 0;
    if (resume_marker == RESUME_MAGIC)
        resume_marker = 0;
}

/* The second word commits the Project generation independently of the
   Sound. Zero revokes it without losing the previous generation. */
void PANEL d05_resume_project_begin(void)
{
    resume_session[1] = 0;
    (void)resume_session[1];
    d05_resume_discard();
}

static PANEL void resume_project_ready(void)
{
    uint32_t generation = resume_session[0]+1;
    if (generation == 0 || generation == UINT32_MAX)
        generation = 1;
    resume_session[0] = generation;
    resume_session[1] = ~generation;
}

static PANEL uint32_t resume_generation(void)
{
    uint32_t generation = resume_session[0];
    return resume_session[1] && resume_session[1] == ~generation ? generation : 0;
}

void PANEL d05_resume_audition(void)
{
    /* Audition never replaces the last committed resume record. */
    resume_dirty = 0;
    resume_volatile = 1;
}

void PANEL d05_resume_edit(void)
{
    if (!resume_volatile)
        resume_dirty = 1;
}

void PANEL d05_resume_selected(void)
{
    resume_volatile = 0;
    resume_dirty = 1;
}

static PANEL int resume_owner(unsigned kit)
{
    unsigned project = resume_project_slot;
    if (project >= 128 || kit >= D05_KIT_SLOTS ||
        word(resume_project) != STOCK_RECORD_HEAD || word(resume_project+4) != 23 ||
        word(resume_project+0x199330) != kit)
        return -1;
    return (project << 8) | kit;
}

static PANEL void resume_restore(unsigned kit)
{
    if (resume_marker != RESUME_MAGIC)
        return;
    int owner = resume_owner(kit);
    uint32_t generation = owner < 0 ? 0 : resume_generation();
    if (generation && resume_word(4) == RESUME_VERSION &&
        resume_word(8) == (unsigned)owner &&
        resume_word(RESUME_CRC) == crc32(resume_cs1+4, RESUME_CRC-4) &&
        resume_word(12) == generation &&
        d05_kit_set_working(resume_cs1+RESUME_RECORD))
        return;
    d05_resume_discard();
}

static PANEL void resume_flush(unsigned kit)
{
    if (!resume_dirty)
        return;
    unsigned epoch = resume_epoch;
    int owner = resume_owner(kit);
    uint32_t generation = owner < 0 ? 0 : resume_generation();
    if (!generation)
        return; /* Stock may still be publishing the working Project. */
    resume_dirty = 0;

    uint8_t entry[RESUME_BYTES];
    zero_bytes(entry, sizeof entry);
    put_word(entry+4, RESUME_VERSION);
    put_word(entry+8, owner);
    put_word(entry+12, generation);
    const char *name = d05_audition_name();
    if (name)
        copy_bytes(entry+RESUME_RECORD, working, D05_SOUND_RECORD_SIZE);
    if (!d05_record_refresh(entry+RESUME_RECORD, d05_patch, name ? name : "INIT")) {
        d05_resume_discard();
        return;
    }
    put_word(entry+RESUME_CRC, crc32(entry+4, RESUME_CRC-4));
    if (epoch != resume_epoch)
        return;
    resume_marker = 0;
    copy_bytes(resume_cs1+4, entry+4, RESUME_BYTES-4);
    /* Publish atomically with respect to the stock Project task. The read
       also orders the body write before the final commit marker. */
    unsigned short sr;
    __asm__ volatile ("move.w %%sr,%0\n\tmove.w #0x2700,%%sr" : "=d"(sr) :: "memory", "cc");
    if (epoch == resume_epoch && resume_word(RESUME_CRC) ==
        word(entry+RESUME_CRC))
        resume_marker = RESUME_MAGIC;
    __asm__ volatile ("move.w %0,%%sr" :: "d"(sr) : "memory", "cc");
}

static PANEL int read(void *drive, unsigned sector, unsigned size, void *target)
{
    unsigned progress[4];
    zero_bytes(progress, sizeof progress);
    return read_sectors(drive, sector, size, target, progress);
}

static PANEL int write(void *drive, unsigned sector, unsigned size, const void *source)
{
    unsigned progress[4];
    zero_bytes(progress, sizeof progress);
    return write_sectors(drive, sector, size, source, progress, 0);
}

static PANEL uint32_t fnv(uint32_t hash, const uint8_t *p, unsigned size)
{
    while (size--)
        hash = (hash ^ *p++) * 16777619u;
    return hash;
}

static PANEL int project_partition(unsigned sector, unsigned size)
{
    return size == PROJECT_BYTES && sector >= 0x80000 && sector < 0x100000 && !(sector & 0xfff);
}

static PANEL int empty_sectors(void *drive, unsigned start, unsigned count)
{
    while (count--) {
        if (read(drive, start++, SECTOR, scratch) || !blank(scratch, SECTOR))
            return 0;
    }
    return 1;
}

static PANEL int legacy_valid(const uint8_t *p, uint32_t fingerprint)
{
    return word(p) == LEGACY_MAGIC && p[4] == 1 && p[5] < 2 &&
           word(p+8) == fingerprint && word(p+LEGACY_BYTES-4) == crc32(p, LEGACY_BYTES-4);
}

static PANEL void seal_header(void)
{
    put_word(bank+HEADER_CRC, crc32(bank, HEADER_CRC));
}

/* Fold complete sectors in wire order, substituting the staged redo pages. */
static PANEL int body_crc(unsigned first, unsigned count, uint32_t *crc)
{
    *crc = 0;
    for (unsigned page = 1; page < 49; ++page) {
        const uint8_t *source = scratch;
        if (page >= first && page-first < count)
            source = journal+(page-first+2)*SECTOR;
        else if (read(home_drive, home_sector+BANK_SECTOR+page, SECTOR, scratch))
            return 0;
        *crc = sector_crc(*crc, source, SECTOR);
    }
    return 1;
}

static PANEL int valid_header(const uint8_t *p)
{
    return word(p) == BANK_MAGIC && word(p+4) == 0x00010200 &&
           word(p+8) == BANK_BYTES && word(p+12) == 0x015e0040 &&
           word(p+HEADER_CRC) == crc32(p, HEADER_CRC);
}



static PANEL void make_header(void)
{
    put_word(bank, BANK_MAGIC);
    put_word(bank+4, 0x00010200);
    put_word(bank+8, BANK_BYTES);
    put_word(bank+12, 0x015e0040);
    put_word(bank+16, 1);
    bank[OWNER] = 255;
    copy_bytes(bank+BINDING, binding, sizeof binding);
    seal_header();
}

/* The intent sector is written after the redo payload for normal saves.
   The final bank header commits a replay and is always written last. */
static PANEL void make_intent(unsigned kind, unsigned page, unsigned count, const uint8_t *old_binding)
{
    zero_bytes(journal, SECTOR);
    put_word(journal, INTENT_MAGIC);
    journal[4] = kind;
    journal[5] = page;
    journal[6] = count;
    copy_bytes(journal+8, binding, sizeof binding);
    if (old_binding)
        copy_bytes(journal+40, old_binding, sizeof binding);
    put_word(journal+72, crc32(journal+SECTOR, (count+1)*SECTOR));
    put_word(journal+HEADER_CRC, crc32(journal, HEADER_CRC));
}

static PANEL int clear_intent(void *drive, unsigned sector)
{
    zero_bytes(scratch, SECTOR);
    return write(drive, sector+JOURNAL_SECTOR, SECTOR, scratch);
}

static PANEL int write_checked(void *drive, unsigned sector, const uint8_t *data)
{
    return write(drive, sector, SECTOR, data) || read(drive, sector, SECTOR, scratch) ||
           !identical(scratch, data, SECTOR);
}

static PANEL int write_redo(void *drive, unsigned sector)
{
    unsigned count = journal[6], page = journal[5];
    for (unsigned i = 0; i < count; ++i)
        if (write_checked(drive, sector+BANK_SECTOR+page+i, journal+(i+2)*SECTOR))
            return 1;
    return write_checked(drive, sector+BANK_SECTOR, journal+SECTOR) || clear_intent(drive, sector);
}

static PANEL int recover(void *drive, unsigned sector)
{
    if (read(drive, sector+JOURNAL_SECTOR, sizeof journal, journal))
        return 0;
    if (blank(journal, SECTOR))
        return 1;
    if (word(journal) != INTENT_MAGIC ||
        word(journal+HEADER_CRC) != crc32(journal, HEADER_CRC))
        return 0;
    if (journal[4] == INITIAL && identical(journal+8, binding, sizeof binding)) {
        retry_initial = 1;
        return 1;
    }
    unsigned count = journal[6], page = journal[5];
    if (journal[4] != PAGES || count > 2 || (count && (!page || page+count > 49)) ||
        word(journal+72) != crc32(journal+SECTOR, (count+1)*SECTOR) ||
        !valid_header(journal+SECTOR))
        return 0;
    if (identical(journal+8, binding, sizeof binding) &&
        identical(journal+SECTOR+BINDING, binding, sizeof binding))
        return !write_redo(drive, sector);
    if (!count && identical(journal+40, binding, sizeof binding))
        return !clear_intent(drive, sector);
    return 0;
}

static PANEL int initial_write(void *drive, unsigned sector)
{
    make_intent(INITIAL, 0, 0, 0);
    if (write_checked(drive, sector+JOURNAL_SECTOR, journal))
        return 0;
    uint32_t crc = 0;
    for (unsigned page = 1; page < 49; ++page) {
        unsigned offset = page*SECTOR;
        if (durable) {
            if (read(home_drive, home_sector+BANK_SECTOR+page, SECTOR, pages))
                return 0;
        } else {
            zero_bytes(pages, SECTOR);
            for (unsigned i = 0; i < SECTOR; ++i) {
                unsigned pos = offset+i;
                if (pos >= LEGACY && pos < LEGACY+LEGACY_BYTES)
                    pages[i] = archive[pos-LEGACY];
                else if (pos >= WORKING && pos < LEGACY && bank[DRAFT_FLAGS])
                    pages[i] = archive[16+2*D05_SOUND_RECORD_SIZE+pos-WORKING];
            }
        }
        crc = sector_crc(crc, pages, SECTOR);
        if (write_checked(drive, sector+BANK_SECTOR+page, pages))
            return 0;
    }
    put_word(bank+BODY_CRC, crc);
    if (!durable) {
        put_word(bank+LEGACY_CRC, crc32(archive, LEGACY_BYTES));
        if (bank[DRAFT_FLAGS])
            put_word(bank+DRAFT_CRC, crc32(archive+16+2*D05_SOUND_RECORD_SIZE, D05_SOUND_RECORD_SIZE));
        else {
            zero_bytes(pages, D05_SOUND_RECORD_SIZE);
            put_word(bank+DRAFT_CRC, crc32(pages, D05_SOUND_RECORD_SIZE));
        }
    }
    seal_header();
    return !write_checked(drive, sector+BANK_SECTOR, bank) && !clear_intent(drive, sector);
}

static PANEL int materialize(void)
{
    if (blocked || !home_sector || protected_slot(home_drive, (home_sector>>12)-128))
        return 0;
    if (durable)
        return !read(home_drive, home_sector+BANK_SECTOR, SECTOR, scratch) &&
               identical(scratch, bank, SECTOR);
    if (!retry_initial && !empty_sectors(home_drive, home_sector+BANK_SECTOR, 61))
        return 0;
    make_header();
    durable = initial_write(home_drive, home_sector);
    retry_initial = !durable;
    return durable;
}

static PANEL int stage_pages(void *drive, unsigned sector, unsigned first, unsigned count,
                             const uint8_t *old_binding)
{
    copy_bytes(journal+SECTOR, bank, SECTOR);
    make_intent(PAGES, first, count, old_binding);
    return write(drive, sector+JOURNAL_SECTOR+1, (count+1)*SECTOR, journal+SECTOR) ||
           write_checked(drive, sector+JOURNAL_SECTOR, journal);
}

static PANEL int commit_pages(unsigned first, unsigned count)
{
    uint32_t crc;
    if (count) {
        if (!body_crc(first, count, &crc)) {
            blocked = 1;
            return 0;
        }
        put_word(bank+BODY_CRC, crc);
    }
    put_word(bank+16, word(bank+16)+1);
    seal_header();
    if (!stage_pages(home_drive, home_sector, first, count, 0) && !write_redo(home_drive, home_sector))
        return 1;
    blocked = 1;
    return 0;
}

void PANEL d05_kits_reset(void)
{
    home_drive = 0;
    home_sector = 0;
    ++activation;
    durable = blocked = retry_initial = 0;
    applied_kit = retained_slot = -1;
    retained_offset = 0;
    reload_pending = 0;
    zero_bytes(bank, sizeof bank);
    zero_bytes(working, sizeof working);
    zero_bytes(binding, sizeof binding);
}

int PANEL d05_kit_loading(void)
{
    return retained_slot >= 0;
}

unsigned PANEL d05_kit_enabled(unsigned slot)
{
    return !d05_kit_loading() && !blocked && slot < D05_KIT_SLOTS && bit(ENABLE, slot);
}



const uint8_t *PANEL d05_legacy_record(unsigned index)
{
    if (d05_kit_loading() || !(bank[ARCHIVE_FLAGS] & 1) || index >= 3)
        return 0;
    const uint8_t *record = archive+16+index*D05_SOUND_RECORD_SIZE;
    return valid_record(record) ? record : 0;
}

unsigned PANEL d05_legacy_selected(void)
{
    return archive[5];
}

int PANEL d05_kit_set_working(const uint8_t *record)
{
    if (!valid_record(record))
        return 0;
    copy_bytes(working, record, sizeof working);
    d05_kit_publish(working);
    return 1;
}

static PANEL void *lock_home(void)
{
    void *drive = home_drive;
    if (!drive)
        return 0;
    void *lock = (uint8_t *)drive+0x24e78;
    return try_drive_lock(lock) ? lock : 0;
}

int PANEL __attribute__((noinline)) d05_kit_enable(unsigned slot, int enabled)
{
    if (slot >= D05_KIT_SLOTS || blocked || d05_kit_loading())
        return 0;
    void *lock = lock_home();
    if (!lock)
        return 0;
    int success = materialize();
    if (success) {
        set_bit(ENABLE, slot, enabled);
        success = commit_pages(0, 0);
    }
    unlock_drive(lock);
    if (success && !enabled)
        d05_resume_discard();
    return success;
}

static PANEL int save_record(unsigned slot, const uint8_t *record, int enable)
{
    if (slot >= D05_KIT_SLOTS || !valid_record(record) || blocked || d05_kit_loading())
        return 0;
    void *lock = lock_home();
    if (!lock)
        return 0;
    unsigned offset = record_offset(slot);
    unsigned first = offset/SECTOR;
    unsigned count = (offset+D05_SOUND_RECORD_SIZE-1)/SECTOR-first+1;
    int success = materialize() &&
        !read(home_drive, home_sector+BANK_SECTOR+first, count*SECTOR, journal+2*SECTOR);
    if (success) {
        copy_bytes(journal+2*SECTOR+offset%SECTOR, record, D05_SOUND_RECORD_SIZE);
        put_word(bank+RECORD_CRC+4*slot, crc32(record, D05_SOUND_RECORD_SIZE));
        set_bit(PRESENT, slot, 1);
        if (enable)
            set_bit(ENABLE, slot, 1);
        success = commit_pages(first, count);
    }
    unlock_drive(lock);
    return success;
}

int PANEL d05_capture_working_record(uint8_t *record, const char *name)
{
    if (!d05_working_ready())
        return 0;
    const char *current = d05_audition_name();
    if (current)
        copy_bytes(record, working, D05_SOUND_RECORD_SIZE);
    else
        zero_bytes(record, D05_SOUND_RECORD_SIZE);
    return d05_record_refresh(record, d05_patch, name ? name : current ? current : "INIT");
}

static PANEL int save_working(unsigned slot)
{
    uint8_t record[D05_SOUND_RECORD_SIZE];
    return d05_capture_working_record(record, 0) && save_record(slot, record, 1);
}

static uint8_t paired_save_failed;

void PANEL d05_paired_kit_save(void *context, int slot, const void *name)
{
    unsigned current = d05_current_kit_index();
    paired_save_failed = 0;
    if ((unsigned)slot < D05_KIT_SLOTS && current < D05_KIT_SLOTS && d05_kit_loading()) {
        paired_save_failed = 2;
        return;
    }
    if ((unsigned)slot < D05_KIT_SLOTS && current < D05_KIT_SLOTS && blocked) {
        paired_save_failed = 1;
        return;
    }
    if ((unsigned)slot < D05_KIT_SLOTS && d05_kit_enabled(current)) {
        uintptr_t vtable = *(const uintptr_t *)context;
        int (*can_save)(void *) = *(void **)(vtable+40);
        if (!can_save(context) || !save_working(slot)) {
            paired_save_failed = 1;
            return;
        }
    }
    ((void (*)(void *, int, const void *))STOCK_KIT_SAVE_TARGET)(context, slot, name);
}

const char *PANEL d05_paired_save_text(const char *stock)
{
    if (paired_save_failed == 2)
        return "D05 KIT LOADING";
    return paired_save_failed ? "D05 KIT SAVE FAILED" : stock;
}

void PANEL d05_paired_kit_reload(void *context)
{
    ((void (*)(void *))STOCK_KIT_RELOAD_TARGET)(context);
    d05_kit_note_reload();
}

void PANEL d05_paired_kit_reload_all(void *context)
{
    ((void (*)(void *))STOCK_KIT_RELOAD_ALL_TARGET)(context);
    d05_kit_note_reload();
}

void PANEL d05_paired_kit_clear(void *kit)
{
    ((void (*)(void *))STOCK_KIT_CLEAR_TARGET)(kit);
    unsigned slot = d05_current_kit_index();
    if (slot >= D05_KIT_SLOTS)
        return;
    ++activation;
    applied_kit = slot;
    reload_pending = 0;
    zero_bytes(working, sizeof working);
    d05_kit_publish_init();
    d05_resume_selected();
}

int PANEL d05_legacy_assign(unsigned index, unsigned slot)
{
    const uint8_t *record = d05_legacy_record(index);
    return record && save_record(slot, record, 0);
}

/* Called in panel or Project task context. The drive mutex serializes
   reads with redo writes. Busy drives leave the activation pending. */
void PANEL d05_kit_apply(unsigned slot, int send)
{
    if (!d05_kit_enabled(slot)) {
        applied_kit = slot;
        return;
    }
    unsigned epoch = activation, revision = d05_patch_revision;
    if (bit(PRESENT, slot)) {
        void *lock = lock_home();
        if (!lock) {
            reload_pending = 1;
            return;
        }
        unsigned offset = record_offset(slot);
        unsigned count = (offset%SECTOR+D05_SOUND_RECORD_SIZE+SECTOR-1)/SECTOR;
        int status = read(home_drive, home_sector+BANK_SECTOR+offset/SECTOR, count*SECTOR, pages);
        const uint8_t *record = pages+offset%SECTOR;
        if (epoch != activation || slot != (unsigned)d05_current_kit_index() ||
            revision != d05_patch_revision) {
            if (epoch == activation && slot == (unsigned)d05_current_kit_index())
                applied_kit = slot; /* A newer edit wins this activation. */
            unlock_drive(lock);
            return;
        }
        applied_kit = slot;
        if (status || word(bank+RECORD_CRC+4*slot) != crc32(record,D05_SOUND_RECORD_SIZE) ||
            !d05_kit_set_working(record)) {
            unlock_drive(lock);
            return;
        }
        unlock_drive(lock);
    } else {
        applied_kit = slot;
        zero_bytes(working, sizeof working);
        d05_kit_publish_init();
    }
    if (send && epoch == activation && slot == (unsigned)d05_current_kit_index())
        d05_send_working_patch();
}

void PANEL d05_kit_note_reload(void)
{
    ++activation;
    if (applied_kit >= 0) {
        d05_resume_discard();
        reload_pending = 1;
    }
}

static PANEL void read_bank(uint32_t legacy_fingerprint);

static PANEL int open_retained_project(void)
{
    void *drive = drive_object();
    if (!drive) {
        retained_offset = 0;
        return 0;
    }
    /* The native mode and I/O helpers take this same recursive mutex. At
       startup the drive task may already own it while scanning the card. */
    void *lock = (uint8_t *)drive+0x24e78;
    if (!try_drive_lock(lock))
        return 0;
    if (drive_mode(drive) != 2) {
        unlock_drive(lock);
        retained_offset = 0;
        return 0;
    }
    unsigned sector = (128u+(unsigned)retained_slot)*0x1000;
    if (retained_offset == PROJECT_BYTES) {
        home_drive = drive;
        home_sector = sector;
        read_bank(retained_legacy);
        unlock_drive(lock);
        retained_slot = -1;
        return 1;
    }
    if (!retained_offset) {
        d05_sha256_init(retained_hash);
        retained_legacy = 2166136261u;
    }

    unsigned bytes = PROJECT_BYTES-retained_offset;
    if (bytes > RETAINED_SLICE)
        bytes = RETAINED_SLICE;
    int status = read(drive, sector+retained_offset/SECTOR, bytes, scan);
    unlock_drive(lock);
    if (status) {
        retained_slot = -1;
        blocked = 1;
        zero_bytes(bank, sizeof bank);
        return 1;
    }
    unsigned blocks = bytes & ~63u;
    d05_sha256_blocks(retained_hash, scan, blocks);
    retained_legacy = fnv(retained_legacy, scan, bytes);
    retained_offset += bytes;
    if (retained_offset == PROJECT_BYTES)
        d05_sha256_finish(retained_hash, binding, scan+blocks, bytes-blocks, PROJECT_BYTES);
    return 0;
}

void PANEL d05_kit_tick(void)
{
    int slot = d05_current_kit_index();
    if (retained_slot >= 0) {
        if (slot >= 0 && (slot != applied_kit || reload_pending)) {
            d05_resume_discard();
            d05_kit_publish_init();
            retained_revision = d05_patch_revision;
            applied_kit = slot;
            reload_pending = 0;
        }
        if (slot >= 0 && open_retained_project()) {
            reload_pending = 0;
            /* A Browser load, USB audition, clear, or live edit wins over
               the deferred cold restore if it ran during the scan. */
            if (d05_patch_revision == retained_revision)
                d05_kit_apply(slot, 0);
            else
                applied_kit = slot;
        }
        resume_flush(slot);
        return;
    }
    if (slot != applied_kit)
        d05_resume_discard();
    if (slot >= 0 && (slot != applied_kit || reload_pending) && d05_working_ready()) {
        reload_pending = 0;
        d05_kit_apply(slot, applied_kit >= 0);
    }
    resume_flush(slot);
}

/* The native project cache has two distinct image buffers. Preserve each
   binding so opening a cached project does not need another primary read. */
static PANEL ProjectRead *project_cache(const uint8_t *image)
{
    switch ((uintptr_t)image) {
    case 0x4044b1b8: return &project_reads[0];
    case 0x4064249c: return &project_reads[1];
    default: return 0;
    }
}

static PANEL void remember_project(ProjectRead *entry, const uint8_t *image, void *drive,
                                   unsigned sector, unsigned size)
{
    if (!entry)
        return;
    entry->image = image;
    entry->drive = drive;
    entry->sector = sector;
    d05_sha256(entry->digest, image, size);
    entry->legacy_fingerprint = fnv(2166136261u, image, size);
}

int PANEL d05_project_slot_read(void *drive, unsigned sector, unsigned size, uint8_t *image, void *progress)
{
    ProjectRead *entry = project_cache(image);
    const int status = read_sectors(drive, sector, size, image, progress);
    if (entry)
        entry->image = 0;
    if (!status && project_partition(sector, size))
        remember_project(entry, image, drive, sector, size);
    return status;
}

void PANEL d05_kits_project_read(const uint8_t *project)
{
    d05_kits_reset();
    const ProjectRead *entry = project_cache(project);
    if (!entry || entry->image != project || word(project-4) != (entry->sector>>12)-128) {
        if ((uintptr_t)project == 0x20000104) {
            unsigned slot = *(const volatile uint8_t *)0x20000051;
            if (slot < 128) {
                retained_revision = d05_patch_revision;
                retained_slot = slot;
                if (resume_generation())
                    resume_restore(d05_current_kit_index());
                else {
                    /* On upgrade or after an interrupted Project transition,
                       revoke any cache before provisioning an identity. */
                    d05_resume_project_begin();
                    resume_project_ready();
                }
            }
        }
        return;
    }
    home_drive = entry->drive;
    home_sector = entry->sector;
    copy_bytes(binding, entry->digest, sizeof binding);
    void *lock = lock_home();
    if (lock) {
        read_bank(entry->legacy_fingerprint);
        unlock_drive(lock);
    } else {
        blocked = 1;
    }
    resume_project_ready();
}

static PANEL void read_bank(uint32_t legacy_fingerprint)
{
    uint32_t crc;
    if (!recover(home_drive, home_sector) ||
        read(home_drive, home_sector+BANK_SECTOR, SECTOR, bank))
        goto fail;
    if (valid_header(bank) && identical(bank+BINDING, binding, sizeof binding) &&
        body_crc(0, 0, &crc) && word(bank+BODY_CRC) == crc &&
        !read(home_drive, home_sector+BANK_SECTOR+LEGACY/SECTOR, 4*SECTOR, scan)) {
        copy_bytes(archive, scan+LEGACY%SECTOR, sizeof archive);
        if (word(bank+LEGACY_CRC) == crc32(archive, sizeof archive)) {
            durable = 1;
            return;
        }
    }
    if ((!retry_initial && (!blank(bank, SECTOR) ||
         !empty_sectors(home_drive, home_sector+BANK_SECTOR+1, 48))) ||
        read(home_drive, home_sector+LEGACY_SECTOR, LEGACY_BYTES, archive))
        goto fail;
    zero_bytes(bank, sizeof bank);
    if (legacy_valid(archive, legacy_fingerprint)) {
        bank[ARCHIVE_FLAGS] = 1;
        if (valid_record(archive+16+2*D05_SOUND_RECORD_SIZE))
            bank[DRAFT_FLAGS] = 3;
    } else if (blank(archive, LEGACY_BYTES)) {
        zero_bytes(archive, sizeof archive);
    } else {
        goto fail;
    }
    return;
fail:
    blocked = 1;
    zero_bytes(bank, sizeof bank);
}

static PANEL int project_slot_write(void *drive, unsigned sector, unsigned size, const uint8_t *image,
                                 void *progress, unsigned flag)
{
    if (!project_partition(sector, size))
        return write_sectors(drive, sector, size, image, progress, flag);
    if (d05_kit_loading())
        return 1;
    if (!durable && !blocked && bank[ARCHIVE_FLAGS] && !materialize())
        return 1;
    if (!durable) {
        int status = write_sectors(drive, sector, size, image, progress, flag);
        if (!status) {
            remember_project(project_cache(image), image, drive, sector, size);
            if (!blocked) {
                int changed_home = home_drive != drive || home_sector != sector;
                home_drive = drive;
                home_sector = sector;
                d05_sha256(binding, image, size);
                /* A clean Project has no companion to copy to Save As.
                   Adopt the native destination without claiming its tail. */
                if (changed_home && !empty_sectors(drive, sector+LEGACY_SECTOR, 64))
                    blocked = 1;
            }
        }
        return status;
    }
    if (blocked)
        return 1;

    uint8_t old_binding[32];
    copy_bytes(old_binding, binding, sizeof binding);
    int same_slot = sector == home_sector && drive == home_drive;
    if (same_slot) {
        if (read(drive, sector+BANK_SECTOR, SECTOR, scratch) || !identical(scratch, bank, SECTOR))
            return 1;
    } else if (!empty_sectors(drive, sector+LEGACY_SECTOR, 64)) {
        return 1;
    }
    d05_sha256(binding, image, size);
    copy_bytes(bank+BINDING, binding, sizeof binding);
    seal_header();
    if ((same_slot && stage_pages(drive, sector, 0, 0, old_binding)) ||
        (!same_slot && !initial_write(drive, sector))) {
        copy_bytes(binding, old_binding, sizeof binding);
        copy_bytes(bank+BINDING, binding, sizeof binding);
        seal_header();
        blocked = same_slot;
        return 1;
    }
    int status = write_sectors(drive, sector, size, image, progress, flag);
    if (!status && same_slot)
        status = write_redo(drive, sector);
    if (status) {
        copy_bytes(binding, old_binding, sizeof binding);
        copy_bytes(bank+BINDING, binding, sizeof binding);
        seal_header();
        blocked = same_slot;
        return status;
    }
    home_drive = drive;
    home_sector = sector;
    remember_project(project_cache(image), image, drive, sector, size);
    return 0;
}


int PANEL d05_project_slot_write(void *drive, unsigned sector, unsigned size, const uint8_t *image,
                                 void *progress, unsigned flag)
{
    if (!project_partition(sector, size))
        return write_sectors(drive, sector, size, image, progress, flag);
    void *lock = (uint8_t *)drive+0x24e78;
    if (!try_drive_lock(lock))
        return 1;
    ++activation;
    int status = project_slot_write(drive, sector, size, image, progress, flag);
    unlock_drive(lock);
    return status;
}
