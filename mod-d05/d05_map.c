#include "stock_values.h"

#include "d05_map.h"

/* Roland D-05 Parameter Guide, MIDI Implementation sections 3.5–3.8. */
enum {
    NUM, NOTE_1, NOTE_2, KEY_FOLLOW, LFO_MODE, POLARITY, BEND_MODE,
    WAVE, LFO_SELECT, BIAS, LFO_WAVE, SYNC, LOW_HZ, HIGH_HZ, Q,
    MUTE, KEY_MODE, TONE_SELECT, CHASE_MODE, MIDI_BASIC, MIDI_OFF, TYPE_NUMBER
};
enum {
    OUTPUT_MODE = 0x1d, REVERB_TYPE, REVERB_BALANCE,
    CHORUS_TYPE = 0x2a, CHORUS_RATE, CHORUS_DEPTH, CHORUS_BALANCE
};

#define FIELD(area, label, offset, max, add, scale, fmt) \
    {label, offset, max, add, scale, area, fmt}
#define P(label, offset, max) FIELD(D05_PARTIAL, label, offset, max, 0, 1, NUM)
#define PS(label, offset, max, add) FIELD(D05_PARTIAL, label, offset, max, add, 1, NUM)
#define PF(label, offset, max, fmt) FIELD(D05_PARTIAL, label, offset, max, 0, 1, fmt)
#define T(label, offset, max) FIELD(D05_TONE, label, offset, max, 0, 1, NUM)
#define TS(label, offset, max, add) FIELD(D05_TONE, label, offset, max, add, 1, NUM)
#define TF(label, offset, max, fmt) FIELD(D05_TONE, label, offset, max, 0, 1, fmt)
#define G(label, offset, max) FIELD(D05_PATCH, label, offset, max, 0, 1, NUM)
#define GS(label, offset, max, add) FIELD(D05_PATCH, label, offset, max, add, 1, NUM)
#define GF(label, offset, max, fmt) FIELD(D05_PATCH, label, offset, max, 0, 1, fmt)

static const D05Param filter[] = {
    P("CUT", 0x0d, 100), P("RES", 0x0e, 30), PF("TRK", 0x0f, 14, KEY_FOLLOW),
    P("EVD", 0x12, 100), P("DKF", 0x14, 4),
    PF("BPT", 0x10, 127, BIAS), PS("BLV", 0x11, 14, -7), {0},
    P("VEL", 0x13, 100), P("TKF", 0x15, 4),
};

static const D05Param oscillator[] = {
    PF("CRSE", 0x00, 72, NOTE_1), PS("FINE", 0x01, 100, -50),
    PF("KFLW", 0x02, 16, KEY_FOLLOW), PF("LFO", 0x03, 3, LFO_MODE),
    PF("PENV", 0x04, 2, POLARITY), PF("BEND", 0x05, 2, BEND_MODE),
    PF("WAVE", 0x06, 1, WAVE), PS("PCM", 0x07, 99, 1),
};

static const D05Param osc1[] = {
    PF("TUN", 0x00, 72, NOTE_1), PS("FIN", 0x01, 100, -50),
    TS("STR", 0x0a, 6, 1), {0}, {0},
    PF("WAV", 0x06, 1, WAVE), PS("PCM", 0x07, 99, 1), P("PW", 0x08, 100),
};

static const D05Param pulse[] = {
    P("PW", 0x08, 100), PS("VELO", 0x09, 14, -7),
    PF("LFO", 0x0a, 5, LFO_SELECT), P("DEPT", 0x0b, 100),
    PS("AFT", 0x0c, 14, -7),
};

#define FIVE_STAGE_ENV(start) \
    P("L1", start+5, 100), P("L2", start+6, 100), P("L3", start+7, 100), \
    P("SUS", start+8, 100), FIELD(D05_PARTIAL, "END", start+9, 1, 0, 100, NUM), \
    P("T1", start, 100), P("T2", start+1, 100), P("T3", start+2, 100), \
    P("T4", start+3, 100), P("T5", start+4, 100)

static const D05Param filter_env[] = {FIVE_STAGE_ENV(0x16)};
static const D05Param amp_env[] = {FIVE_STAGE_ENV(0x27)};

static const D05Param filter_mod[] = {
    PF("LFO", 0x20, 5, LFO_SELECT), P("DEPT", 0x21, 100),
    PS("AFT", 0x22, 14, -7),
};

#define TVA_LEVEL P("LVL", 0x23, 100)
const D05Param d05_partial_level = TVA_LEVEL;
static const D05Param amp[] = {
    TVA_LEVEL, PS("VEL", 0x24, 100, -50),
    PF("BPT", 0x25, 127, BIAS), PS("BLV", 0x26, 12, -12),
    P("T1V", 0x31, 4), P("TKF", 0x32, 4),
    PF("LFO", 0x33, 5, LFO_SELECT), P("LFD", 0x34, 100),
    PS("AFT", 0x35, 14, -7),
};

static const D05Param pitch_env[] = {
    TS("L0", 0x11, 100, -50), TS("L1", 0x12, 100, -50), TS("L2", 0x13, 100, -50),
    TS("SUS", 0x14, 100, -50), TS("END", 0x15, 100, -50),
    T("T1", 0x0d, 50), T("T2", 0x0e, 50), T("T3", 0x0f, 50),
    T("T4", 0x10, 50), PF("PEN", 0x04, 2, POLARITY),
};

static const D05Param tone[] = {
    TS("STRC", 0x0a, 6, 1), TF("MUTE", D05_TONE_MUTE_OFFSET, 3, MUTE), T("BAL", 0x2f, 100),
    T("VELO", 0x0b, 2), T("TKFL", 0x0c, 4), T("LFOD", 0x16, 100),
    T("LEVR", 0x17, 100), T("AFT", 0x18, 100),
};

#define LFO(prefix, start, sync_max) \
    TF(prefix "WV", start, 3, LFO_WAVE), T(prefix "RT", start+1, 100), \
    T(prefix "DL", start+2, 100), TF(prefix "SY", start+3, sync_max, SYNC)

static const D05Param lfo1_lfo2[] = {LFO("1", 0x19, 2), LFO("2", 0x1d, 1)};
static const D05Param lfo3[] = {LFO("3", 0x21, 1)};

#define TONE_FX(area) \
    FIELD(area, "TYPE", CHORUS_TYPE, 7, 1, 1, NUM), \
    FIELD(area, "RATE", CHORUS_RATE, 100, 0, 1, NUM), \
    FIELD(area, "DEPT", CHORUS_DEPTH, 100, 0, 1, NUM), \
    FIELD(area, "CBAL", CHORUS_BALANCE, 100, 0, 1, NUM), \
    FIELD(area, "LOHZ", 0x25, 15, 0, 1, LOW_HZ), FIELD(area, "LOGN", 0x26, 24, -12, 1, NUM), \
    FIELD(area, "HIHZ", 0x27, 21, 0, 1, HIGH_HZ), FIELD(area, "HI Q", 0x28, 8, 0, 1, Q), \
    FIELD(area, "HIGN", 0x29, 24, -12, 1, NUM)

static const D05Param lower_fx[] = {TONE_FX(D05_LOWER_TONE)};
static const D05Param upper_fx[] = {TONE_FX(D05_UPPER_TONE)};

#define TONE_EQ(area) \
    FIELD(area, "LOF", 0x25, 15, 0, 1, LOW_HZ), FIELD(area, "LOG", 0x26, 24, -12, 1, NUM), \
    FIELD(area, "HIF", 0x27, 21, 0, 1, HIGH_HZ), FIELD(area, "HIG", 0x29, 24, -12, 1, NUM), \
    FIELD(area, "HIQ", 0x28, 8, 0, 1, Q)

static const D05Param eq[] = {TONE_EQ(D05_UPPER_TONE), TONE_EQ(D05_LOWER_TONE)};

static const D05Param patch_fx[] = {
    GS("OUT", OUTPUT_MODE, 3, 1), GS("REV", REVERB_TYPE, 31, 1),
    G("RBAL", REVERB_BALANCE, 100),
    G("VOL", 0x20, 100), G("TBAL", 0x21, 100), GF("CHAS", 0x22, 2, CHASE_MODE),
    G("CLVL", 0x23, 100), G("CTIM", 0x24, 100),
};

static const D05Param reverb[] = {
    FIELD(D05_PATCH, "TYP", REVERB_TYPE, 31, 1, 1, TYPE_NUMBER),
    G("MIX", REVERB_BALANCE, 100), GS("STR", OUTPUT_MODE, 3, 1),
};

#define CHORUS_ROW(area) \
    FIELD(area, "TYP", CHORUS_TYPE, 7, 1, 1, TYPE_NUMBER), \
    FIELD(area, "SPD", CHORUS_RATE, 100, 0, 1, NUM), \
    FIELD(area, "DEP", CHORUS_DEPTH, 100, 0, 1, NUM), \
    FIELD(area, "BAL", CHORUS_BALANCE, 100, 0, 1, NUM)

static const D05Param chorus[] = {CHORUS_ROW(D05_UPPER_TONE), {0}, CHORUS_ROW(D05_LOWER_TONE)};

static const D05Param patch_play[] = {
    GF("MODE", 0x12, 8, KEY_MODE), GF("SPLT", 0x13, 60, NOTE_2),
    GF("PORT", 0x14, 2, TONE_SELECT), GF("HOLD", 0x15, 2, TONE_SELECT),
    G("PTIM", 0x1c, 100), G("BEND", 0x1a, 12), GS("AFT", 0x1b, 24, -12),
};

static const D05Param patch_tuning[] = {
    GS("UKSH", 0x16, 48, -24), GS("LKSH", 0x17, 48, -24),
    GS("UFNE", 0x18, 100, -50), GS("LFNE", 0x19, 100, -50),
};

static const D05Param patch_midi[] = {
    GF("TXCH", 0x25, 16, MIDI_BASIC), GF("RXCH", 0x26, 16, MIDI_OFF),
    GF("TXPC", 0x27, 100, MIDI_OFF),
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
#define PAGE(name, params, graph) {name, params, COUNT(params), graph}

static const D05Page partial_pages[] = {
    PAGE("FILTER", filter, D05_GRAPH_NONE),
    PAGE("OSC", oscillator, D05_GRAPH_NONE),
    PAGE("PULSE WIDTH", pulse, D05_GRAPH_NONE),
    PAGE("FILTER ENV", filter_env, D05_GRAPH_TVF),
    PAGE("FILTER MOD", filter_mod, D05_GRAPH_NONE),
    PAGE("AMP", amp, D05_GRAPH_NONE),
    PAGE("AMP ENV", amp_env, D05_GRAPH_TVA),
    {"PITCH ENV", pitch_env, D05_PENV_SWITCH, D05_GRAPH_PITCH},
    PAGE("TONE", tone, D05_GRAPH_NONE),
    PAGE("LFO 1/2", lfo1_lfo2, D05_GRAPH_NONE),
    PAGE("LFO 3", lfo3, D05_GRAPH_NONE),
    [D05_OSC1_PAGE] = PAGE("OSC1", osc1, D05_GRAPH_NONE),
    [D05_PENV_KNOBS_PAGE] = PAGE("PENV", pitch_env, D05_GRAPH_NONE),
    [D05_ENVA_KNOBS_PAGE] = PAGE("ENVA", amp_env, D05_GRAPH_NONE),
};

static const D05Page common_pages[] = {
    PAGE("COMMON FX", patch_fx, D05_GRAPH_NONE),
    PAGE("LOWER FX", lower_fx, D05_GRAPH_NONE),
    PAGE("UPPER FX", upper_fx, D05_GRAPH_NONE),
    PAGE("PLAY MODE", patch_play, D05_GRAPH_NONE),
    PAGE("TUNING", patch_tuning, D05_GRAPH_NONE),
    PAGE("MIDI", patch_midi, D05_GRAPH_NONE),
    [D05_EQ_PAGE] = PAGE("EQ", eq, D05_GRAPH_NONE),
    [D05_REV_PAGE] = PAGE("REV", reverb, D05_GRAPH_NONE),
    [D05_CHR_PAGE] = PAGE("CHR", chorus, D05_GRAPH_NONE),
};

/* Rows follow the nine panel positions, with the primary view first. */
static const uint8_t panel_pages[D05_POS_COUNT][2] = {
    [D05_POS_PERF] = {D05_TONE_PAGE, D05_TONE_PAGE},
    [D05_POS_ARP] = {D05_FILTER_MOD_PAGE, D05_FILTER_MOD_PAGE},
    [D05_POS_NOTE] = {D05_OSC_PAGE, D05_OSC_PAGE},
    [D05_POS_OSC1] = {D05_OSC1_PAGE, D05_PENV_KNOBS_PAGE},
    [D05_POS_OSC2] = {D05_PULSE_PAGE, D05_PULSE_PAGE},
    [D05_POS_FILTERS] = {D05_FILTER_PAGE, D05_FILTER_PAGE},
    [D05_POS_AMP] = {D05_ENVA_KNOBS_PAGE, D05_TVA_ENVELOPE_PAGE},
    [D05_POS_ENV] = {D05_TVF_ENVELOPE_PAGE, D05_TVF_ENVELOPE_PAGE},
    [D05_POS_LFO] = {D05_LFO12_PAGE, D05_LFO3_PAGE},
};

unsigned d05_partial_page_for_position(unsigned position, unsigned second)
{
    return panel_pages[position][!!second];
}

/* Two values per LED position, with the low bit identifying its second view. */
unsigned d05_page_led(unsigned track, unsigned page, unsigned env_knobs)
{
    if (track >= D05_FX) {
        static const uint8_t positions[] = {
            D05_POS_PERF, D05_POS_OSC2, D05_POS_OSC1, D05_POS_NOTE,
            D05_POS_ENV, D05_POS_ARP, D05_POS_FILTERS,
            [D05_REV_PAGE] = D05_POS_ENV, [D05_CHR_PAGE] = D05_POS_FILTERS,
        };
        return positions[page] * 2;
    }
    if (page == D05_TVF_ENVELOPE_PAGE)
        return D05_POS_ENV * 2 + !env_knobs;
    if (page == D05_PENV_GRAPH_PAGE)
        return D05_POS_OSC1 * 2 + 1;
    if (page == D05_AMP_PAGE)
        return D05_POS_AMP * 2;
    for (unsigned i = 0; i < D05_POS_COUNT; ++i)
        for (unsigned second = 0; second < 2; ++second)
            if (panel_pages[i][second] == page)
                return i * 2 + second;
    return D05_POS_FILTERS * 2;
}

unsigned d05_page_count(unsigned track)
{
    if (track < D05_FX)
        return COUNT(partial_pages);
    if (track == D05_FX)
        return COUNT(common_pages);
    if (track == D05_CV)
        return D05_EQ_PAGE;
    return 0;
}

const D05Page *d05_page(unsigned track, unsigned page)
{
    if (page >= d05_page_count(track))
        return 0;
    return &(track < D05_FX ? partial_pages : common_pages)[page];
}

static unsigned tone_base(unsigned track)
{
    return track < D05_LOWER_P1 ? 128 : 320;
}

unsigned d05_mute_address(unsigned track)
{
    return tone_base(track) + D05_TONE_MUTE_OFFSET;
}

unsigned d05_coarse_step(const D05Param *param)
{
    /* Stock MKI filter frequency advances four whole displayed units.
       Stock tuning, filter and envelope numeric controls use eight. */
    if ((param->area == D05_PARTIAL && param->offset == 0x0d) ||
        param->format == LOW_HZ || param->format == HIGH_HZ)
        return 4;
    switch (param->format) {
    case NUM: case NOTE_1: case NOTE_2: case BIAS:
        return param->max > 8 ? 8 : 1;
    default:
        return 1;
    }
}

unsigned d05_address(unsigned track, const D05Param *param)
{
    static const uint16_t partial_bases[] = {0, 64, 192, 256};

    switch (param->area) {
    case D05_PARTIAL:
        return partial_bases[track] + param->offset;
    case D05_TONE:
        return tone_base(track) + param->offset;
    case D05_LOWER_TONE:
        return 320 + param->offset;
    case D05_UPPER_TONE:
        return 128 + param->offset;
    default:
        return 384 + param->offset;
    }
}

static void copy_value(char *out, const char *value)
{
    do {
        *out++ = *value;
    } while (*value++);
}

static void print_number(char *out, int number)
{
    unsigned hundreds = 0;
    unsigned tens = 0;

    if (number < 0) {
        *out++ = '-';
        number = -number;
    }
    while (number >= 100) {
        number -= 100;
        ++hundreds;
    }
    while (number >= 10) {
        number -= 10;
        ++tens;
    }
    if (hundreds)
        *out++ = (char)('0' + hundreds);
    if (hundreds || tens)
        *out++ = (char)('0' + tens);
    *out++ = (char)('0' + number);
    *out = '\0';
}

static void print_note(char *out, unsigned note, unsigned octave)
{
    static const char pitches[] = STOCK_NOTE_LETTERS;
    static const unsigned sharps = 0x54a;

    while (note >= 12) {
        note -= 12;
        ++octave;
    }
    *out++ = pitches[note];
    if ((sharps >> note) & 1)
        *out++ = '#';
    *out++ = (char)('0' + octave);
    *out = '\0';
}

void d05_format_value(const D05Param *param, unsigned raw, char out[5])
{
    static const char *const follow[] = {
        "-1", "-1/2", "-1/4", "0", "1/8", "1/4", "3/8", "1/2", "5/8",
        "3/4", "7/8", "1", "5/4", "3/2", "2", "S1", "S2",
    };
    static const char *const lfo_mode[] = {"OFF", "(+)", "(-)", "A&L"};
    static const char *const bend_mode[] = {"OFF", "KFLW", "NORM"};
    static const char *const wave[] = {"SQR", "SAW"};
    static const char *const lfo[] = {"+1", "-1", "+2", "-2", "+3", "-3"};
    static const char *const lfo_wave[] = {"TRI", "SAW", "SQR", "RAND"};
    static const char *const sync[] = {"OFF", "ON", "KEY"};
    static const char *const low_hz[] = {
        "63", "75", "88", "105", "125", "150", "175", "210",
        "250", "300", "350", "420", "500", "600", "700", "840",
    };
    static const char *const high_hz[] = {
        "250", "300", "350", "420", "500", "600", "700", "840",
        "1.0k", "1.2k", "1.4k", "1.7k", "2.0k", "2.4k", "2.8k",
        "3.4k", "4.0k", "4.8k", "5.7k", "6.7k", "8.0k", "9.5k",
    };
    static const char *const q[] = {"0.3", "0.5", "0.7", "1.0", "1.4", "2.0", "3.0", "4.2", "6.0"};
    static const char *const mute[] = {"00", "01", "10", "11"};
    static const char *const key_mode[] = {"WHOL", "DUAL", "SPLT", "SEP", "WH-S", "DU-S", "SP-U", "SP-L", "SE-S"};
    static const char *const tones[] = {"U", "L", "UL"};
    static const char *const chase[] = {"UL", "ULL", "ULU"};

    if (raw > param->max) {
        copy_value(out, "?");
        return;
    }

    const char *const *labels;
    switch (param->format) {
    case KEY_FOLLOW: labels = follow; break;
    case LFO_MODE:
    case POLARITY: labels = lfo_mode; break;
    case BEND_MODE: labels = bend_mode; break;
    case WAVE: labels = wave; break;
    case LFO_SELECT: labels = lfo; break;
    case LFO_WAVE: labels = lfo_wave; break;
    case SYNC: labels = sync; break;
    case LOW_HZ: labels = low_hz; break;
    case HIGH_HZ: labels = high_hz; break;
    case Q: labels = q; break;
    case MUTE: labels = mute; break;
    case KEY_MODE: labels = key_mode; break;
    case TONE_SELECT: labels = tones; break;
    case CHASE_MODE: labels = chase; break;
    case NOTE_1: print_note(out, raw, 1); return;
    case NOTE_2: print_note(out, raw, 2); return;
    case TYPE_NUMBER:
        raw += param->display_add;
        out[0] = '0' + raw / 10;
        out[1] = '0' + raw % 10;
        out[2] = 0;
        return;
    case BIAS:
        *out++ = raw < 64 ? '<' : '>';
        print_note(out, (raw & 63) + 9, 1);
        return;
    case MIDI_BASIC:
    case MIDI_OFF:
        if (raw == 0) {
            copy_value(out, param->format == MIDI_BASIC ? "BASE" : "OFF");
            return;
        }
        /* fall through */
    default:
        print_number(out, (int)raw * param->display_scale + param->display_add);
        return;
    }
    copy_value(out, labels[raw]);
}

const char *d05_fx_type_name(unsigned page, unsigned raw)
{
    static const char *const reverb_names[] = {
        "SMALL HALL", "MEDIUM HALL", "LARGE HALL", "CHAPEL",
        "BOX", "SM METAL RM", "SMALL ROOM", "MEDIUM ROOM",
        "MED LARGE RM", "LARGE ROOM", "S DELAY 102", "X DELAY 180",
        "X DELAY 224", "XDL 148/296", "SHORT GATE", "LONG GATE",
        "BANK REV 17", "BANK REV 18", "BANK REV 19", "BANK REV 20",
        "BANK REV 21", "BANK REV 22", "BANK REV 23", "BANK REV 24",
        "BANK REV 25", "BANK REV 26", "BANK REV 27", "BANK REV 28",
        "BANK REV 29", "BANK REV 30", "BANK REV 31", "BANK REV 32",
    };
    static const char *const chorus_names[] = {
        "CHORUS 1", "CHORUS 2", "FLANGER 1", "FLANGER 2", "FEEDBACK CHORUS",
        "TREMOLO", "CHORUS TREMOLO", "DIMENSION",
    };
    if (page == D05_REV_PAGE)
        return raw < COUNT(reverb_names) ? reverb_names[raw] : "?";
    return raw < COUNT(chorus_names) ? chorus_names[raw] : "?";
}

#ifndef D05_FIRMWARE_COMPACT_ONLY
void d05_decode_name(const uint8_t patch[D05_PATCH_SIZE], unsigned area, char *out)
{
    static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz1234567890-";
    unsigned base = 384;
    unsigned count = D05_PATCH_NAME_SIZE;

    if (area == D05_UPPER_TONE || area == D05_LOWER_TONE) {
        base = area == D05_UPPER_TONE ? 128 : 320;
        count = D05_TONE_NAME_SIZE;
    }
    for (unsigned i = 0; i < count; ++i) {
        unsigned raw = patch[base + i];
        out[i] = raw < sizeof(alphabet) - 1 ? alphabet[raw] : '?';
    }
    while (count && out[count - 1] == ' ')
        --count;
    out[count] = '\0';
}
#endif


void d05_pcm_name(unsigned raw, char out[7])
{
    /* Roland D-05 sound list, PCM waveform indications. */
    static const char names[76][7] = {
        "MARMBA", "VIBES", "XYLO1", "XYLO2", "LOG_BS", "HAMMER", "JPNDRM", "KALMBA",
        "PLUCK", "CHINK", "AGOGO", "3ANGLE", "BELLS", "NAILS", "PICK", "LPIANO",
        "MPIANO", "HPIANO", "HARPSI", "HARP", "ORGPRC", "STEEL", "NYLON", "EGUIT1",
        "EGUIT2", "DIRT", "P_BASS", "POP", "THUMP", "UPRITE", "CLARNT", "BREATH",
        "STEAM", "FLUTEH", "FLUTEL", "GUIRO", "INDFLT", "HARMO", "LIPS1", "LIPS2",
        "TRUMPT", "BONES", "CONTRA", "CELLO", "VIOBOW", "VIOLNS", "PIZZ", "DRAWBR",
        "HORGAN", "LORGAN", "EP_LP1", "EP_LP2", "CLAVLP", "HC_LP", "EP_LP1", "AB_LP",
        "EB_LP2", "EB_LP3", "EG_LP", "CELLLP", "VIOLLP", "REEDLP", "SAXIP1", "SAXLP2",
        "AAH_LP", "OOH_LP", "MANLP1", "SPECT1", "SPECT2", "SPECT3", "SPECT4", "SPECT5",
        "SPECT6", "SPECT7", "MANLP2", "NOISE",
    };
    if (raw < COUNT(names)) {
        for (unsigned i = 0; i < 7; ++i)
            out[i] = names[raw][i];
        return;
    }
    unsigned loop = raw < 100 ? raw - 75 : 24;
    out[0] = 'L';
    out[1] = 'O';
    out[2] = 'O';
    out[3] = 'P';
    out[4] = '0' + loop / 10;
    out[5] = '0' + loop % 10;
    out[6] = 0;
}
