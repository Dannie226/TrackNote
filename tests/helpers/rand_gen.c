#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char buf[64] = {0};
size_t off = 0;
size_t len = 0;

uint64_t ctr = 0;

uint32_t key[8] = {
    0x01020304, 0x05060708, 0x090A0B0C, 0x0D0E0F10,
    0x11121314, 0x15161718, 0x191A1B1C, 0x1D1E1F20,
};

// The constant first 4 words of the ChaCha20 state.
const uint32_t c0 = 0x61707865; // expa
const uint32_t c1 = 0x3320646e; // nd 3
const uint32_t c2 = 0x79622d32; // 2-by
const uint32_t c3 = 0x6b206574; // te k

#define ROTL(v, r) (((v) << (r)) | ((v) >> (32 - r)))

void quarterRound(uint32_t block[16], size_t start, size_t lOff) {
    size_t x = start;
    size_t y = 0;

    uint32_t v[4] = {0};

    for (size_t i = 0; i < 4; i++) {
        size_t ind = y * 4 + x;
        v[i] = block[ind];

        y++;
        x = (x + lOff) & 3;
    }

    uint32_t a = v[0];
    uint32_t b = v[1];
    uint32_t c = v[2];
    uint32_t d = v[3];

    a += b;
    d ^= a;
    d = ROTL(d, 16);
    c += d;
    b ^= c;
    b = ROTL(b, 12);
    a += b;
    d ^= a;
    d = ROTL(d, 8);
    c += d;
    b ^= c;
    b = ROTL(b, 7);

    v[0] = a;
    v[1] = b;
    v[2] = c;
    v[3] = d;

    x = start;
    y = 0;

    for (size_t i = 0; i < 4; i++) {
        size_t ind = y * 4 + x;
        block[ind] = v[i];

        y++;
        x = (x + lOff) & 3;
    }
}

void runBlock() {
    uint32_t ctr0 = ((ctr >> 0x00) & 0xFFFFFFFF);
    uint32_t ctr1 = ((ctr >> 0x20) & 0xFFFFFFFF);

    uint32_t initial[16] = {
        c0,     c1,     c2,     c3,     key[0], key[1], key[2], key[3],
        key[4], key[5], key[6], key[7], ctr0,   ctr1,   0,      0,
    };

    uint32_t x[16] = {0};

    memcpy(x, initial, sizeof(initial));

    for (size_t i = 0; i < 10; i++) {
        quarterRound(x, 0, 0);
        quarterRound(x, 1, 0);
        quarterRound(x, 2, 0);
        quarterRound(x, 3, 0);

        quarterRound(x, 0, 1);
        quarterRound(x, 1, 1);
        quarterRound(x, 2, 1);
        quarterRound(x, 3, 1);
    }

    for (size_t i = 0; i < 16; i++) {
        x[i] += initial[i];
    }

    memcpy(buf, x, 64);
}

uint16_t file_read() {
    if (len == 0) {
        runBlock();
        ctr++;
        len = 64;
        off = 0;
    }

    uint16_t r = 0;
    memcpy(&r, buf + off, 2);
    len -= 2;
    off += 2;

    return r;
}

char rand_char(const char* charset) {
    size_t setLen = strlen(charset);

    uint16_t max = 65535;
    max /= setLen;
    max *= setLen;

    uint16_t v = 0;

    do {
        v = file_read();
    } while (v > max);

    return charset[v % setLen];
}

int main() {
    FILE* out = fopen("./rand.txt", "w");

    const char* chars = "abcdefghijklmnopqrstuvwxyz";

    char* b = malloc(1024);
    size_t l = 0;

    for (size_t i = 0; i < 128 * 1024; i++) {
        char c = rand_char(chars);

        b[l] = c;
        l++;

        if (l == 1024 - 1) {
            b[l] = '\n';
            l++;
            i++;
            fwrite(b, sizeof(char), l, out);

            l = 0;
        }
    }

    free(b);
    fclose(out);
}
