#ifndef D05_PROJECT_H
#define D05_PROJECT_H
extern unsigned d05_last_drive, d05_last_slot;
int active_drive_browser(void);
int d05_drive_focus(void);
void d05_select_bank(unsigned bank);

#include <stdint.h>

#define D05_POOL_SLOTS 128
#define D05_SOUND_RECORD_SIZE 350
#define D05_DRIVE_READ_SIZE 366
#define D05_DRIVE_SLOTS 4096

int d05_track_view(void);
int d05_editor_draws(void);
int d05_editor_view(void);
const char *d05_working_kit_name(unsigned *number);
int d05_cv_sound_view(void);
void d05_open_cv_browser(void);
int d05_cv_browser_visible(void);
int d05_browser_load_working(uint8_t *browser);
int d05_send_working_patch(void);
int d05_working_ready(void);
int d05_record_refresh(uint8_t *record, const uint8_t *patch, const char *name);
int d05_capture_working_record(uint8_t *record, const char *name);
const char *d05_library_slot_name(unsigned drive, unsigned slot);
int d05_drive_slot_writable(unsigned slot);
int d05_store_working_sound(unsigned drive, unsigned slot, int confirmed, const char *name);
int d05_update_cv_browser(void);
uint16_t d05_drive_typed_banks(void);
int d05_record_is_typed(const uint8_t *record);
enum { D05_KIT_SLOTS = 64 };
int d05_current_kit_index(void);
int d05_kit_loading(void);
void d05_resume_discard(void);
void d05_resume_project_begin(void);
void d05_resume_audition(void);
void d05_resume_edit(void);
void d05_resume_selected(void);
unsigned d05_kit_enabled(unsigned slot);
int d05_kit_enable(unsigned slot, int enabled);
void d05_kit_apply(unsigned slot, int send);
void d05_kit_note_reload(void);
void d05_kit_tick(void);
const uint8_t *d05_legacy_record(unsigned index);
unsigned d05_legacy_selected(void);
int d05_legacy_assign(unsigned index, unsigned slot);
int d05_kit_set_working(const uint8_t *record);
void d05_kits_project_read(const uint8_t *project);
void d05_kits_reset(void);
int d05_unpack_audition(uint8_t *patch, const uint8_t *record);
const char *d05_audition_name(void);
enum { D05_STORAGE_NONE, D05_SENDING_PATCH };

extern volatile uint8_t d05_storage_status;

#endif
