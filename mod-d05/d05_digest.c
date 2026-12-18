#include <stdint.h>

#define PANEL __attribute__((section(".panel.text")))

static const uint32_t constants[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2,
};

static inline uint32_t rot(uint32_t x, unsigned shift)
{
    return (x >> shift) | (x << (32 - shift));
}

static PANEL void block(uint32_t *hash, const uint8_t *input)
{
    uint32_t w[64];
    for (unsigned i = 0; i < 16; ++i) {
        const uint8_t *p = input + 4*i;
        w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    }
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t x = w[i-15], y = w[i-2];
        w[i] = w[i-16] + (rot(x,7) ^ rot(x,18) ^ (x>>3)) + w[i-7] +
               (rot(y,17) ^ rot(y,19) ^ (y>>10));
    }
    uint32_t a=hash[0], b=hash[1], c=hash[2], d=hash[3];
    uint32_t e=hash[4], f=hash[5], g=hash[6], h=hash[7];
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t t = h + (rot(e,6) ^ rot(e,11) ^ rot(e,25)) + ((e & f) ^ (~e & g)) + constants[i] + w[i];
        uint32_t u = (rot(a,2) ^ rot(a,13) ^ rot(a,22)) + ((a & b) ^ (a & c) ^ (b & c));
        h=g; g=f; f=e; e=d+t; d=c; c=b; b=a; a=t+u;
    }
    hash[0]+=a; hash[1]+=b; hash[2]+=c; hash[3]+=d;
    hash[4]+=e; hash[5]+=f; hash[6]+=g; hash[7]+=h;
}

void PANEL d05_sha256_init(uint32_t *hash)
{
    static const uint32_t initial[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    ((void (*)(void *, const void *, unsigned))0x40075ab8)(hash, initial, sizeof initial);
}

void PANEL d05_sha256_blocks(uint32_t *hash, const uint8_t *input, unsigned size)
{
    while (size >= 64) {
        block(hash, input);
        input += 64;
        size -= 64;
    }
}

void PANEL d05_sha256_finish(uint32_t *hash, uint8_t *out, const uint8_t *input,
                             unsigned size, unsigned total_bytes)
{
    uint8_t tail[128];
    unsigned total = size < 56 ? 64 : 128;
    for (unsigned i = 0; i < total; ++i)
        tail[i] = i < size ? input[i] : i == size ? 0x80 : 0;
    for (unsigned i = 0; i < 4; ++i)
        tail[total-1-i] = (total_bytes * 8) >> (8*i);
    block(hash, tail);
    if (total == 128)
        block(hash, tail+64);
    for (unsigned i = 0; i < 32; ++i)
        out[i] = hash[i/4] >> (24 - 8*(i%4));
}

void PANEL d05_sha256(uint8_t *out, const uint8_t *input, unsigned size)
{
    uint32_t hash[8];
    unsigned blocks = size & ~63u;
    d05_sha256_init(hash);
    d05_sha256_blocks(hash, input, blocks);
    d05_sha256_finish(hash, out, input+blocks, size-blocks, size);
}
