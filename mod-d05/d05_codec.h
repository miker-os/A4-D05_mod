#ifndef D05_CODEC_H
#define D05_CODEC_H

#include "d05_map.h"

#define D05_CODEC_BASE 291u
#define D05_CODEC_MIN (D05_CODEC_BASE + 1u)
#define D05_CODEC_MAX (D05_CODEC_MIN + 2u * 96u)

/* The output buffer holds D05_CODEC_MAX bytes. Returns length or zero. */
unsigned d05_encode(uint8_t *out, const uint8_t *patch);

/* The destination holds D05_PATCH_SIZE bytes. Returns zero for malformed
   payloads, leaving the destination untouched. Tone names decode as spaces. */
int d05_decode(uint8_t *patch, const uint8_t *encoded, unsigned length);

#define D05_PACKED_PAYLOAD_SIZE 273u

/* Project Sound and +Drive record body. */
int d05_compact_pack(uint8_t *out, const uint8_t *patch);
void d05_compact_unpack(uint8_t *patch, const uint8_t *body, const char *name);
void d05_compact_name(char *name, const uint8_t *patch);

#endif
