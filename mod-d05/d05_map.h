#ifndef D05_MAP_H
#define D05_MAP_H

#include <stdint.h>

#define D05_PATCH_SIZE 448u
#define D05_PATCH_NAME_SIZE 18u
#define D05_TONE_NAME_SIZE 10u
#define D05_TONE_MUTE_OFFSET 0x2eu

enum {
    D05_UPPER_P1, D05_UPPER_P2, D05_LOWER_P1, D05_LOWER_P2, D05_FX, D05_CV
};

enum {
    D05_PARTIAL, D05_TONE, D05_PATCH, D05_LOWER_TONE, D05_UPPER_TONE
};

enum {
    D05_GRAPH_NONE, D05_GRAPH_TVF, D05_GRAPH_TVA, D05_GRAPH_PITCH
};

enum {
    D05_FILTER_PAGE, D05_OSC_PAGE, D05_PULSE_PAGE, D05_TVF_ENVELOPE_PAGE,
    D05_FILTER_MOD_PAGE, D05_AMP_PAGE,
    D05_TVA_ENVELOPE_PAGE = 6, D05_PENV_GRAPH_PAGE = 7, D05_TONE_PAGE = 8,
    D05_LFO12_PAGE, D05_LFO3_PAGE,
    D05_OSC1_PAGE = 11, D05_PENV_KNOBS_PAGE = 12, D05_ENVA_KNOBS_PAGE = 13,
};
enum { D05_ENV_L1 = 0, D05_ENV_END = 4, D05_ENV_T1 = 5, D05_ENV_T5 = 9 };
enum { D05_PENV_L0 = 0, D05_PENV_SUS = 3, D05_PENV_END = 4, D05_PENV_T1 = 5, D05_PENV_T4 = 8 };
enum { D05_OSC1_STR = 2, D05_OSC1_PCM = 6, D05_PENV_SWITCH = 9, D05_LEVEL_ENCODER = 10 };
enum { D05_LEVEL_EDIT = D05_LEVEL_ENCODER + 1, D05_PARTIAL_SELECTED };
enum { D05_EQ_PAGE = 6, D05_REV_PAGE, D05_CHR_PAGE };
enum { D05_REV_TYPE, D05_REV_MIX, D05_REV_ROUTING };
enum { D05_CHR_UPPER_TYPE = 0, D05_CHR_LOWER_TYPE = 5 };

typedef struct {
    char label[3]; /* Stock cells display up to three glyphs. */
    uint8_t offset;
    uint8_t max;
    int8_t display_add;
    uint8_t display_scale;
    uint8_t area;
    uint8_t format;
} D05Param;

typedef struct {
    const D05Param *params;
    uint8_t count;
    /* TVF and TVA: five times and five levels. Pitch: four times and five levels. */

} D05Page;

enum {
    D05_POS_PERF, D05_POS_ARP, D05_POS_NOTE, D05_POS_OSC1, D05_POS_OSC2,
    D05_POS_FILTERS, D05_POS_AMP, D05_POS_ENV, D05_POS_LFO, D05_POS_COUNT
};

unsigned d05_partial_page_for_position(unsigned position, unsigned second);
unsigned d05_page_led(unsigned track, unsigned page, unsigned env_knobs);
unsigned d05_page_count(unsigned track);
const D05Page *d05_page(unsigned track, unsigned page);
extern const D05Param d05_patch_volume;

/* Index in the assembled 448-byte patch, equivalent to a base-128 address. */
unsigned d05_address(unsigned track, const D05Param *param);
unsigned d05_mute_address(unsigned track);
unsigned d05_coarse_step(const D05Param *param);

/* Formats up to four characters plus a terminating NUL. */
void d05_format_value(const D05Param *param, unsigned raw, char out[5]);
const char *d05_fx_type_name(unsigned page, unsigned raw);

/* area is D05_PATCH, D05_LOWER_TONE or D05_UPPER_TONE. */
void d05_decode_name(const uint8_t patch[D05_PATCH_SIZE], unsigned area, char *out);
void d05_pcm_name(unsigned raw, char out[7]);

#endif
