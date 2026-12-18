#include "d05_codec.h"

#ifndef D05_FIRMWARE_COMPACT_ONLY
/* The order is Upper P1/P2/Common, Lower P1/P2/Common and Patch Common.
   Each block has 64 bytes, with Extension bytes at the end. */
static const uint8_t extension_start[] = {54, 54, 48, 54, 54, 48, 40};
static const uint8_t retained_start[] = {0, 0, 10, 0, 0, 10, 0};

unsigned d05_encode(uint8_t *out, const uint8_t *patch)
{
    for (unsigned i = 0; i < D05_PATCH_SIZE; ++i)
        if (patch[i] > 127)
            return 0;

    unsigned pending = 0, bits = 0, write = 0;
    unsigned extensions = 0, index = 0;
    for (unsigned block = 0; block < sizeof extension_start; ++block) {
        const uint8_t *data = patch + block * 64;
        for (unsigned i = retained_start[block]; i < extension_start[block]; ++i) {
            pending |= (unsigned)data[i] << bits;
            bits += 7;
            if (bits >= 8) {
                out[write++] = pending & 255;
                pending >>= 8;
                bits -= 8;
            }
        }
        for (unsigned i = extension_start[block]; i < 64; ++i, ++index) {
            if (data[i]) {
                unsigned offset = D05_CODEC_MIN + 2 * extensions++;
                out[offset] = index;
                out[offset + 1] = data[i];
            }
        }
    }
    out[write] = pending;
    out[D05_CODEC_BASE] = extensions;
    return D05_CODEC_MIN + 2 * extensions;
}

int d05_decode(uint8_t *patch, const uint8_t *encoded, unsigned length)
{
    if (length < D05_CODEC_MIN || length > D05_CODEC_MAX)
        return 0;

    unsigned extensions = encoded[D05_CODEC_BASE];
    if (length != D05_CODEC_MIN + 2 * extensions || (encoded[D05_CODEC_BASE - 1] & 0xf0))
        return 0;

    const uint8_t *pairs = encoded + D05_CODEC_MIN;
    for (unsigned i = 0; i < extensions; ++i) {
        unsigned index = pairs[i * 2], value = pairs[i * 2 + 1];
        if (index >= 96 || (i && index <= pairs[(i - 1) * 2]) || !value || value > 127)
            return 0;
    }

    unsigned pending = 0, bits = 0, read = 0, pair = 0, index = 0;
    for (unsigned block = 0; block < sizeof extension_start; ++block) {
        uint8_t *data = patch + block * 64;
        for (unsigned i = 0; i < retained_start[block]; ++i)
            data[i] = 0;
        for (unsigned i = retained_start[block]; i < extension_start[block]; ++i) {
            if (bits < 7) {
                pending |= (unsigned)encoded[read++] << bits;
                bits += 8;
            }
            data[i] = pending & 127;
            pending >>= 7;
            bits -= 7;
        }
        for (unsigned i = extension_start[block]; i < 64; ++i, ++index) {
            data[i] = 0;
            if (pair < extensions && index == pairs[pair * 2]) {
                data[i] = pairs[pair * 2 + 1];
                ++pair;
            }
        }
    }
    return 1;
}
#endif

/* Exclude both tone names, the patch name, its three MIDI settings, and
   each block's extension. The retained 311 seven-bit values occupy 273 bytes. */
static const uint8_t compact_start[] = {0, 0, 10, 0, 0, 10, 18};
static const uint8_t compact_end[] = {54, 54, 48, 54, 54, 48, 37};
static const char patch_alphabet[] =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz1234567890-";

int d05_compact_pack(uint8_t *out, const uint8_t *patch)
{
    unsigned pending = 0, bits = 0;
    for (unsigned block = 0; block < sizeof compact_start; ++block) {
        for (unsigned i = compact_start[block]; i < compact_end[block]; ++i) {
            unsigned value = patch[block * 64 + i];
            if (value > 127)
                return 0;
            pending |= value << bits;
            bits += 7;
            if (bits >= 8) {
                *out++ = pending;
                pending >>= 8;
                bits -= 8;
            }
        }
    }
    *out = pending;
    return 1;
}

#ifndef D05_FIRMWARE_COMPACT_ONLY
void d05_compact_name(char *name, const uint8_t *patch)
{
    unsigned length = 0;
    for (unsigned i = 0; i < 15; ++i) {
        unsigned code = patch[6 * 64 + i];
        char letter = code < sizeof patch_alphabet ? patch_alphabet[code] : ' ';
        if (letter >= 'a' && letter <= 'z')
            letter -= 'a' - 'A';
        name[i] = letter ? letter : ' ';
        if (name[i] != ' ')
            length = i + 1;
    }
    for (unsigned i = length; i < 16; ++i)
        name[i] = 0;
    if (!length) {
        name[0] = 'D';
        name[1] = '0';
        name[2] = '5';
    }
}
#endif

void d05_compact_unpack(uint8_t *patch, const uint8_t *body, const char *name)
{
    for (unsigned i = 0; i < D05_PATCH_SIZE; ++i)
        patch[i] = 0;
    unsigned pending = 0, bits = 0;
    for (unsigned block = 0; block < sizeof compact_start; ++block) {
        for (unsigned i = compact_start[block]; i < compact_end[block]; ++i) {
            if (bits < 7) {
                pending |= (unsigned)*body++ << bits;
                bits += 8;
            }
            patch[block * 64 + i] = pending & 127;
            pending >>= 7;
            bits -= 7;
        }
    }
    for (unsigned i = 0; i < 15 && name[i]; ++i)
        for (unsigned code = 1; code < sizeof patch_alphabet - 1; ++code)
            if (name[i] == patch_alphabet[code]) {
                patch[6 * 64 + i] = code;
                break;
            }
}
