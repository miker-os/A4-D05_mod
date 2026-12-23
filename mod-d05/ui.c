#include "d05_map.h"

#include "d05_project.h"
#include "d05_panel.h"

extern volatile unsigned char d05_active, d05_track, d05_subpage, d05_ready;
extern volatile unsigned char d05_env_knobs, d05_edit_slot, d05_edit_value;
extern volatile unsigned char d05_edit_group, d05_edit_targets;
extern volatile uint32_t d05_patch_revision;
extern unsigned char d05_patch[D05_PATCH_SIZE];

/* MKI MAIN OS 1.56 front buffer. Four vertical pages, bottom page first. */
#define LCD_FRONT (*(uint8_t *volatile *)0x401ed954u)
#define LCD_WIDTH 122u
#define LCD_HEIGHT 32u

/* Compact 3x5 glyphs. Each digit of the octal literal is one row. */
static uint16_t glyph(unsigned ch)
{
    if (ch >= 'a' && ch <= 'z')
        ch -= 'a' - 'A';
    switch (ch) {
    case 'A': return 025755;
    case 'B': return 065656;
    case 'C': return 034443;
    case 'D': return 065556;
    case 'E': return 074647;
    case 'F': return 074644;
    case 'G': return 034557;
    case 'H': return 055755;
    case 'I': return 072227;
    case 'J': return 011156;
    case 'K': return 055655;
    case 'L': return 044447;
    case 'M': return 057555;
    case 'N': return 067755;
    case 'O': return 025552;
    case 'P': return 065644;
    case 'Q': return 025573;
    case 'R': return 065655;
    case 'S': return 034216;
    case 'T': return 072222;
    case 'U': return 055557;
    case 'V': return 055552;
    case 'W': return 055575;
    case 'X': return 055255;
    case 'Y': return 055222;
    case 'Z': return 071247;
    case '0': return 075557;
    case '1': return 026227;
    case '2': return 071247;
    case '3': return 071317;
    case '4': return 055711;
    case '5': return 074617;
    case '6': return 046557;
    case '7': return 071222;
    case '8': return 075757;
    case '9': return 075311;
    case '-': return 000700;
    case '+': return 002720;
    case '/': return 011244;
    case '#': return 027272;
    case '>': return 042124;
    case '<': return 012421;
    case '?': return 061202;
    case '!': return 022202;
    case '(': return 012221;
    case ')': return 042224;
    case '.': return 000002;
    case ':': return 020200;
    case 39: return 022000;
    case '&': return 025257;
    case '*': return 052520;
    default: return 0;
    }
}

void d05_ui_pixel(uint8_t *fb, unsigned x, unsigned y, unsigned color)
{
    if (x >= LCD_WIDTH || y >= LCD_HEIGHT)
        return;

    const unsigned index = 4 * x + 3 - y / 8;
    const unsigned bit = 1u << (y & 7);
    if (color)
        fb[index] |= bit;
    else
        fb[index] &= ~bit;
}

void d05_ui_text(uint8_t *fb, unsigned x, unsigned y, const char *label,
                 unsigned limit, unsigned color)
{
    while (limit-- && *label) {
        unsigned bits = glyph((unsigned char)*label++);
        for (unsigned row = 0; row < 5; ++row) {
            unsigned mask = 4u << (3 * (4 - row));
            for (unsigned col = 0; col < 3; ++col, mask >>= 1) {
                if (bits & mask)
                    d05_ui_pixel(fb, x + col, y + row, color);
            }
        }
        x += 4;
    }
}

static void line(uint8_t *fb, int x0, int y0, int x1, int y1)
{
    const int dx = x1 >= x0 ? x1 - x0 : x0 - x1;
    const int dy = y1 >= y0 ? y0 - y1 : y1 - y0;
    const int sx = x1 >= x0 ? 1 : -1;
    const int sy = y1 >= y0 ? 1 : -1;

    int error = dx + dy;
    for (;;) {
        d05_ui_pixel(fb, x0, y0, 1);
        if (x0 == x1 && y0 == y1)
            return;

        int next = 2 * error;
        if (next >= dy) {
            error += dy;
            x0 += sx;
        }
        if (next <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

static unsigned value_at(unsigned track, const D05Page *page, unsigned slot)
{
    const D05Param *param = &page->params[slot];
    const unsigned value = d05_patch[d05_address(track, param)];
    return value <= param->max ? value : param->max;
}

typedef struct {
    const void *vtable;
    uint32_t width, height, stride;
    uint8_t *pixels;
    const void *display;
    uint32_t flags;
} StockCanvas;

#define CANVAS(fb) {(const void *)0x4017a084, LCD_WIDTH, LCD_HEIGHT, 1, fb, \
                    (const void *)0x4092ede4, 0}
/* The stock parameter page blits its selected dial bitmap into this canvas
   and sends its label to the stock 3x5 font. Coordinates there start at the
   bottom of the display. */
#define stock_bitmap ((const void *(*)(unsigned))0x401334d6)
#define stock_blit ((void (*)(StockCanvas *, const void *, int, int, int))0x4005912c)
#define stock_text ((void (*)(StockCanvas *, const void *, int, int, int, int, const char *))0x40058a48)
#define stock_font ((const void *)0x401e10e8)

int d05_ui_stock_text(uint8_t *fb, int x, int y, const char *text, int count)
{
    StockCanvas canvas = CANVAS(fb);
    const void *font = *(const void *const *)0x40839c78;
    return ((int (*)(StockCanvas *, const void *, int, int, int, int, const char *))
            0x40058a48)(&canvas, font, x, 27 - y, 0, count, text);
}

typedef struct { int x, y; } Point;

static void label(StockCanvas *canvas, int x, int y, const char *s)
{
    stock_text(canvas, stock_font, x, 27 - y, 1, 12, s);
}

static void clear_rect(uint8_t *fb, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    for (unsigned x = x0; x < x1; ++x)
        for (unsigned y = y0; y < y1; ++y)
            d05_ui_pixel(fb, x, y, 0);
}

static void badge(StockCanvas *canvas, const char *name, unsigned selected, unsigned total)
{
    uint8_t *fb = canvas->pixels;
    const int x = 32;
    int marker = x + (total == 2 ? 9 : 6) * selected;
    line(fb, marker, 0, marker + (total == 1 ? 16 : total == 2 ? 7 : 4), 0);
    label(canvas, x + 1, 3, name);
    for (int col = x; col <= x + 16; ++col)
        for (int row = 2; row <= 8; ++row)
            fb[4 * col + 3 - row / 8] ^= 1u << (row & 7);
}

static void draw_envelope_shape(uint8_t *fb, Point *points, unsigned count,
                                int baseline, int mini, int pitch)
{
    const int start = points[0].x;
    const int span = points[count - 1].x - start;
    const int left = mini ? 2 : 51;
    const int width = mini ? 27 : 68;
    for (unsigned i = 0; i < count; ++i) {
        points[i].x = left + ((points[i].x - start) * width + span / 2) / span;
        if (mini)
            points[i].y = 1 + ((points[i].y - 3) * 12 + 12) / 25;
    }
    if (!mini) {
        for (int x = left; x < 121; x += 4)
            d05_ui_pixel(fb, x, baseline, 1);
        unsigned guide_end = count - 1;
        for (unsigned i = pitch ? 0 : 1; i < guide_end; ++i) {
            int direction = points[i].y < baseline ? 1 : -1;
            for (int y = points[i].y + 3 * direction;
                 (baseline - y) * direction >= 0; y += 2 * direction)
                d05_ui_pixel(fb, points[i].x, y, 1);
        }
    }
    for (unsigned i = 1; i < count; ++i) {
        Point a = points[i - 1], b = points[i];
        line(fb, a.x, a.y, b.x, b.y);
    }
    if (!mini)
        for (unsigned i = 0; i < count; ++i)
            for (int x = points[i].x; x <= points[i].x + 1; ++x)
                for (int y = points[i].y - 1; y <= points[i].y; ++y)
                    d05_ui_pixel(fb, x, y, 1);
}

static void time_variant_shape(Point points[7], unsigned track, const D05Page *page)
{
    enum { START = 6, PEAK = 3, BASE = 28, ATTACK_SPAN = 65,
           HOLD_SPAN = 20, RELEASE_SPAN = 25 };
    points[0] = (Point){START, BASE};
    unsigned elapsed = 0, duration = 0;
    for (unsigned i = 0; i < 4; ++i)
        duration += value_at(track, page, D05_ENV_T1 + i);
    for (unsigned i = 1; i <= 4; ++i) {
        elapsed += value_at(track, page, D05_ENV_T1 + i - 1);
        unsigned width = duration ? ((ATTACK_SPAN - 8) * elapsed + duration / 2) / duration : 0;
        points[i].x = START + 2 * i + width;
        points[i].y = BASE - ((BASE - PEAK) * value_at(track, page, D05_ENV_L1 + i - 1) + 50) / 100;
    }
    points[5] = (Point){points[4].x + HOLD_SPAN, points[4].y};
    points[6].x = points[5].x + 2 + ((RELEASE_SPAN - 2) * value_at(track, page, D05_ENV_T5) + 50) / 100;
    points[6].y = value_at(track, page, D05_ENV_END) ? PEAK : BASE;
}

static void pitch_shape(Point points[6], unsigned track, const D05Page *page)
{
    unsigned duration = 0, elapsed = 0;
    for (unsigned i = 0; i < 3; ++i)
        duration += value_at(track, page, D05_PENV_T1 + i);
    points[0].x = 6;
    for (unsigned i = 1; i <= 3; ++i) {
        elapsed += value_at(track, page, D05_PENV_T1 + i - 1);
        points[i].x = 6 + 2 * i + (duration ? (60 * elapsed + duration / 2) / duration : 0);
    }
    points[4].x = points[3].x + 18;
    points[5].x = points[4].x + 2 + (28 * value_at(track, page, D05_PENV_T4) + 25) / 50;
    for (unsigned i = 0; i < 6; ++i) {
        unsigned slot = i < 4 ? D05_PENV_L0 + i : i == 4 ? D05_PENV_SUS : D05_PENV_END;
        points[i].y = 28 - (24 * value_at(track, page, slot) + 50) / 100;
    }
}

static void structure_icon(StockCanvas *canvas, unsigned index, int y)
{
    static const char part1[] = "SSPPSPP";
    static const char part2[] = "SSSSPPP";
    const char upper[] = {part1[index], 0};
    const char lower[] = {part2[index], 0};
    uint8_t *fb = canvas->pixels;
    label(canvas, 2, y, upper);
    label(canvas, 2, y + 8, lower);
    line(fb, 7, y + 2, 29, y + 2);
    if (index == 0 || index == 2 || index == 5) {
        line(fb, 7, y + 10, 29, y + 10);
        line(fb, 29, y + 10, 29, y + 2);
        return;
    }
    line(fb, 7, y + 10, 12, y + 10);
    line(fb, 12, y + 10, 16, y + 6);
    line(fb, 12, y + 2, 16, y + 6);
    line(fb, 16, y + 6, 29, y + 6);
    line(fb, 29, y + 6, 29, y + 2);
    for (int x = 20; x <= 24; ++x)
        for (int row = y + 3; row <= y + 9; ++row)
            d05_ui_pixel(fb, x, row, 0);
    label(canvas, 21, y + 4, "R");
    for (int x = 20; x <= 24; ++x)
        for (int row = y + 3; row <= y + 9; ++row)
            fb[x * 4 + 3 - row / 8] ^= 1u << (row & 7);
}

static void waveform_icon(uint8_t *fb, unsigned x, unsigned y, unsigned saw)
{
    /* Rows from the reviewed MKI PUL and SAW bitmaps, least-significant bit at left. */
    static const uint16_t rows[][7] = {
        {0x3e3, 0x222, 0x222, 0x222, 0x222, 0x222, 0x63e},
        {0x303, 0x282, 0x242, 0x222, 0x212, 0x20a, 0x606},
    };
    for (unsigned row = 0; row < 7; ++row)
        for (unsigned col = 0; col < 11; ++col)
            if (rows[saw][row] & (1u << col))
                d05_ui_pixel(fb, x + col, y + row, 1);
}

__attribute__((section(".panel.text"), noinline))
static void reverb_routing(uint8_t *fb, unsigned route)
{
    /* Native 28×13 routing drawings, ordered by Roland Output Mode. */
    static const uint32_t rows[4][13] __attribute__((section(".panel.rodata"))) = {
        {0x0000005, 0xffffff5, 0x0400515, 0x027c915, 0x0145117, 0x00d60a0,
         0x0064040, 0x00d60a0, 0x0155111, 0x027c911, 0x0400511, 0xffffff1, 0x0000007},
        {0x0000005, 0xfffffe5, 0x0400405, 0x027c805, 0x0145007, 0x00d6000,
         0x0064000, 0x00d6000, 0x0155001, 0x027c801, 0x0400401, 0xfffffe1, 0x0000007},
        {0x0000005, 0xfffffe5, 0x0400405, 0x027c805, 0x0145007, 0x00d6000,
         0x0064000, 0x0054000, 0x0054001, 0x007c001, 0x0000001, 0xfffffe1, 0x0000007},
        {0x0000005, 0xfffffe5, 0x0000005, 0x007c005, 0x0044007, 0x0054000,
         0x0064000, 0x00d6000, 0x0155001, 0x027c801, 0x0400401, 0xfffffe1, 0x0000007},
    };
    clear_rect(fb, 0, 0, 32, 16);
    for (unsigned y = 0; y < 13; ++y)
        for (unsigned x = 0; x < 28; ++x)
            if (rows[route][y] & (1u << x))
                d05_ui_pixel(fb, 2 + x, 1 + y, 1);
}

static void pen_switch(uint8_t *fb, unsigned x, unsigned y, unsigned value)
{
    /* Six-pixel switch outline from the approved stock UI reference. */
    static const uint8_t rows[][9] = {
        {0x1e, 0x3f, 0x3f, 0x3f, 0x33, 0x21, 0x21, 0x33, 0x1e},
        {0x1e, 0x33, 0x21, 0x21, 0x33, 0x3f, 0x3f, 0x3f, 0x1e},
    };
    for (unsigned row = 0; row < 9; ++row)
        for (unsigned col = 0; col < 6; ++col)
            if (rows[!!value][row] & (1u << col))
                d05_ui_pixel(fb, x + col, y + row, 1);
    if (value)
        d05_ui_text(fb, x + 8, y + 2, value == 1 ? "+" : "-", 1, 1);
    else {
        /* The compact zero from the reference fits beside the switch. */
        static const uint8_t off[] = {6, 9, 9, 9, 6};
        for (unsigned row = 0; row < 5; ++row)
            for (unsigned col = 0; col < 4; ++col)
                if (off[row] & (1u << col))
                    d05_ui_pixel(fb, x + 7 + col, y + 2 + row, 1);
    }
}

static unsigned held_values;

static void draw_cells(StockCanvas *canvas, unsigned track, unsigned subpage,
                       const D05Page *page)
{
    for (unsigned i = 0; i < page->count; ++i) {
        const D05Param *param = &page->params[i];
        if (!param->label[0])
            continue;
        int x = 56 + 15 * (i % 5), y = 16 * (i / 5);
        unsigned value = value_at(track, page, i);
        const char *name = param->label;
        char shown[5];
        int pen = subpage == D05_PENV_KNOBS_PAGE && i == D05_PENV_SWITCH;
        int editing = d05_edit_slot == i + 1;
        if (editing || held_values) {
            if (editing)
                value = d05_edit_value;
            if (pen) {
                name = value ? "+" : "OFF";
            } else if (held_values || (!(subpage == D05_OSC1_PAGE && i == D05_OSC1_STR) &&
                       !(track == D05_FX && subpage == D05_REV_PAGE && i == D05_REV_ROUTING))) {
                d05_format_value(param, value, shown);
                if (held_values || !shown[0] || !shown[1] || !shown[2] || !shown[3])
                    name = shown;
            }
        }
        int width = 0;
        while (width < (held_values && name == shown ? 4 : 3) && name[width])
            ++width;
        d05_ui_stock_text(canvas->pixels, (width == 4 && x == 116) ? 107 : x - (4 * width - 1) / 2, y, name, width);

        if (pen)
            pen_switch(canvas->pixels, x - 5, y + 6, value);
        else if (subpage == D05_OSC1_PAGE && i == 5)
            waveform_icon(canvas->pixels, x - 5, y + 7, value);
        else {
            const unsigned position = (127 * value + param->max / 2) / param->max;
            stock_blit(canvas, stock_bitmap(position), x, 21 - y, 1);
        }
    }
}

static void volume_meter(uint8_t *fb)
{
    if (d05_ready) {
        /* Same native four-column meter and 8/127 fill steps as TRK. */
        clear_rect(fb, 0, 0, 4, 16);
        unsigned value = d05_patch[d05_address(0, &d05_patch_volume)];
        unsigned level = (127 * (value > 100 ? 100 : value) + 50) / 100;
        unsigned height = (level + 4) / 8;
        for (unsigned y = 0; y < 16; ++y) {
            if (!(y & 1) || y >= 16 - height) {
                d05_ui_pixel(fb, 0, y, 1);
                d05_ui_pixel(fb, 3, y, 1);
            }
            if (y >= 16 - height) {
                d05_ui_pixel(fb, 1, y, 1);
                d05_ui_pixel(fb, 2, y, 1);
            }
        }
    }
}

void d05_compose(void *host, StockCanvas *canvas)
{
    ((void (*)(void *, StockCanvas *))0x40060726)(host, canvas);
    if (!d05_active && d05_editor_draws() && d05_cv_selected())
        volume_meter(canvas->pixels);
}



static void stock_status(StockCanvas *canvas)
{
    uint8_t *fb = canvas->pixels;
    /* Draw the persistent track and transport layers from the stock host.
       Transient stock dialogs have their own views and can cover this pane. */
    const uint8_t *view = *(const uint8_t *volatile *)0x415cba68;
    uint8_t *host = view ? *(uint8_t *const *)(view + 44) : 0;
    if (host) {
        /* Compose all native layers including the Pattern/chain strip. */
        host[32] = 1;
        ((void (*)(void *, StockCanvas *))0x40060726)(host, canvas);
    }
    for (unsigned x = 49; x < LCD_WIDTH; ++x)
        for (unsigned byte = 0; byte < 4; ++byte)
            fb[4 * x + byte] = 0;
    clear_rect(fb, 32, 0, 49, 9);
    clear_rect(fb, 0, 16, 49, 25);

    volume_meter(fb);
}

static void kit_strip(uint8_t *fb, unsigned track, unsigned subpage, const char *partial,
                      const D05Page *page)
{
    const char *audition = d05_audition_name();
    if (d05_edit_slot && d05_edit_slot != D05_LEVEL_EDIT && track == D05_FX && (subpage == D05_REV_PAGE || subpage == D05_CHR_PAGE)) {
        unsigned type = D05_REV_TYPE;
        if (subpage == D05_CHR_PAGE)
            type = d05_edit_slot > D05_CHR_LOWER_TYPE ? D05_CHR_LOWER_TYPE : D05_CHR_UPPER_TYPE;
        const char *name = d05_fx_type_name(subpage, value_at(track, page, type));
        d05_ui_stock_text(fb, 2, 18, name, 12);
    } else if (d05_edit_slot == D05_LEVEL_EDIT) {
        char value[5];
        d05_format_value(&d05_patch_volume, d05_edit_value, value);
        d05_ui_stock_text(fb, 2, 18, "LEVEL:", 6);
        d05_ui_stock_text(fb, 30, 18, value, 3);
    } else if (d05_edit_slot == D05_PARTIAL_SELECTED) {
        d05_ui_stock_text(fb, 2, 18, partial, 3);
    } else if (track < D05_FX && subpage == D05_OSC1_PAGE) {
        char sample_name[7];
        d05_pcm_name(value_at(track, page, D05_OSC1_PCM), sample_name);
        d05_ui_stock_text(fb, 2, 18, "PCM:", 4);
        d05_ui_stock_text(fb, 22, 18, sample_name, 6);
    } else if (audition) {
        d05_ui_stock_text(fb, 2, 18, audition, 12);
    } else {
        unsigned number;
        const char *kit = d05_working_kit_name(&number);
        if (!kit)
            return;
        char slot[5];
        unsigned count = 0;
        if (number >= 100)
            slot[count++] = '0' + number / 100;
        if (number >= 10)
            slot[count++] = '0' + number / 10 % 10;
        slot[count++] = '0' + number % 10;
        slot[count++] = ':';
        slot[count] = 0;
        d05_ui_stock_text(fb, 2, 18, "KIT", 3);
        d05_ui_stock_text(fb, 14, 18, slot, count);
        d05_ui_stock_text(fb, 14 + 4 * count, 18, kit, 8 - count);
    }
    for (unsigned x = 0; x < 49; ++x)
        fb[4 * x + 1] ^= 0xfe; /* Invert LCD rows 17–23. */
}

static void draw_page(uint8_t *fb, unsigned track, unsigned subpage,
                      const char *partial, const D05Page *page)
{
    static const char *const partial_titles[] = {
        "FILT", "OSC", "PUL", "ENVF", "MOD", "AMP", "ENVA",
        "PENV", "TONE", "LFO", "LFO", "OSC1", "PENV", "ENVA",
    };
    static const char *const common_titles[] = {
        "FX", "LOFX", "UPFX", "PLAY", "TUNE", "MIDI", "EQ", "REV", "CHR",
    };
    StockCanvas canvas = CANVAS(fb);
    stock_status(&canvas);
    kit_strip(fb, track, subpage, partial, page);
    if (track >= D05_FX) {
        badge(&canvas, common_titles[subpage], 0, 1);
        if (subpage == D05_REV_PAGE && d05_edit_slot == D05_REV_ROUTING + 1)
            reverb_routing(fb, d05_edit_value);
        draw_cells(&canvas, track, subpage, page);
        return;
    }

    const int tvf = subpage == D05_TVF_ENVELOPE_PAGE;
    const int tva = subpage == D05_TVA_ENVELOPE_PAGE || subpage == D05_ENVA_KNOBS_PAGE;
    const int pitch = subpage == D05_PENV_GRAPH_PAGE || subpage == D05_PENV_KNOBS_PAGE;
    const int osc1 = subpage == D05_OSC1_PAGE;
    const int graph = tvf ? !d05_env_knobs :
                      subpage == D05_TVA_ENVELOPE_PAGE || subpage == D05_PENV_GRAPH_PAGE;

    unsigned total = osc1 || pitch ? 3 : tvf || tva ||
                     subpage == D05_LFO12_PAGE || subpage == D05_LFO3_PAGE ? 2 : 1;
    unsigned selected = pitch ? 1 + graph : graph || subpage == D05_LFO3_PAGE;
    badge(&canvas, partial_titles[subpage], selected, total);

    const int cell_edit = d05_edit_slot && d05_edit_slot <= 10;
    if (cell_edit && d05_edit_group) {
        /* Group targets share the otherwise unused corner of the status pane. */
        for (unsigned i = 0; i < D05_FX; ++i)
            for (unsigned y = 0; y < 5; ++y)
                for (unsigned x = 0; x < 3; ++x)
                    if (y == 0 || y == 4 || x != 1 || (d05_edit_targets & (1u << i)))
                        d05_ui_pixel(fb, 33 + 4 * i + x, 25 + y, 1);
    }
    const int mini = cell_edit && !graph && (tvf || tva ||
                     (pitch && d05_edit_slot != D05_PENV_SWITCH + 1) ||
                     subpage == D05_FILTER_PAGE);
    if (osc1) {
        StockCanvas inset = CANVAS(fb);
        inset.pixels += 92 * 4;
        structure_icon(&inset, value_at(track, page, D05_OSC1_STR), 1);
    }
    if (!held_values && (graph || mini)) {
        Point points[7];
        const D05Page *env = subpage == D05_FILTER_PAGE ?
                             d05_page(track, D05_TVF_ENVELOPE_PAGE) : page;
        if (pitch)
            pitch_shape(points, track, env);
        else
            time_variant_shape(points, track, env);
        if (mini)
            clear_rect(fb, 0, 0, 32, 16);
        draw_envelope_shape(fb, points, pitch ? 6 : 7, pitch ? 16 : 28, mini, pitch);
    }
    if (!graph || held_values)
        draw_cells(&canvas, track, subpage, page);
}

void d05_draw(void)
{
    static const char *const tracks[] = {"UP1", "UP2", "LP1", "LP2", "FX", "FX"};
    uint8_t *const fb = LCD_FRONT;
    const unsigned track = d05_track;
    const unsigned subpage = d05_subpage;
    const D05Page *page = d05_page(track, subpage);
    if (!fb || !page)
        return;

    for (unsigned i = 0; i < LCD_WIDTH * 4; ++i)
        fb[i] = 0;
    const char *status = 0;
    switch (d05_storage_status) {
    case D05_SENDING_PATCH: status = "SENDING PATCH"; break;
    }
    if (status) {
        d05_ui_text(fb, 2, 1, "ROLAND D-05", 11, 0);
        d05_ui_text(fb, 2, 13, status, 18, 1);
        return;
    }
    if (!d05_ready) {
        for (unsigned col = 0; col < LCD_WIDTH; ++col)
            fb[4 * col + 3] = 0x7f;
        d05_ui_text(fb, 2, 1, "ROLAND D-05", 11, 0);
        d05_ui_text(fb, 2, 13, "NO WORKING SOUND", 17, 1);
        d05_ui_text(fb, 2, 23, "USB AUDITION READY", 18, 1);
        return;
    }

    draw_page(fb, track, subpage, tracks[track], page);
}

typedef struct {
    uint32_t patch_revision;
    uint8_t track, page, env_knobs, ready, status;
    uint8_t edit_slot, edit_value, edit_group, edit_targets;
} EditorFrame;

extern volatile uint8_t d05_kit_menu;
void d05_draw_kit_menu(uint8_t *fb);
unsigned d05_kit_menu_frame(void);

int d05_redraw_editor(volatile uint8_t *host, unsigned was_editor)
{
    static EditorFrame last;
    static unsigned last_menu;
    if ((d05_panel_mode || d05_kit_menu) && LCD_FRONT) {
        unsigned frame = d05_panel_mode ? d05_panel_frame | 0x80000000u : d05_kit_menu_frame();
        if (was_editor && last_menu == frame)
            return 0;
        if (d05_panel_mode)
            d05_panel_draw(LCD_FRONT);
        else
            d05_draw_kit_menu(LCD_FRONT);
        last_menu = frame;
        return 1;
    }
    if (last_menu) {
        was_editor = 0;
        last_menu = 0;
    }
    unsigned held = 0;
    for (unsigned key = 0x30; key <= 0x38; ++key)
        held |= ((unsigned (*)(unsigned))0x40062872)(key);
    if (held != held_values) {
        held_values = held;
        was_editor = 0;
    }
    EditorFrame next;
    next.status = d05_storage_status;
    next.ready = d05_ready;
    const int show_page = !next.status && next.ready;
    next.patch_revision = show_page ? d05_patch_revision : 0;
    next.track = show_page ? d05_track : 0;
    next.page = show_page ? d05_subpage : 0;
    next.env_knobs = show_page ? d05_env_knobs : 0;
    next.edit_slot = show_page ? d05_edit_slot : 0;
    next.edit_value = next.edit_slot ? d05_edit_value : 0;
    next.edit_group = next.edit_slot ? d05_edit_group : 0;
    next.edit_targets = next.edit_slot ? d05_edit_targets : 0;

    /* Stock invalidations include tempo, transport and Pattern changes. */
    volatile uint8_t *dirty = host ? host + 32 : 0;
    const int stock_changed = dirty && *dirty;
    if (stock_changed)
        *dirty = 0;
    if (was_editor && !stock_changed &&
        next.patch_revision == last.patch_revision &&
        next.track == last.track && next.page == last.page && next.env_knobs == last.env_knobs &&
        next.ready == last.ready && next.status == last.status && next.edit_slot == last.edit_slot &&
        next.edit_value == last.edit_value && next.edit_group == last.edit_group &&
        next.edit_targets == last.edit_targets)
        return 0;

    d05_draw();
    ((void (*)(void *, const void *, unsigned))0x40075ab8)(&last, &next, sizeof last);
    return 1;
}
