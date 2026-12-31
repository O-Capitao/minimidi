#ifndef MM_SAMPLER_FIXTURES_H
#define MM_SAMPLER_FIXTURES_H

#include <stdint.h>
#include <stdio.h>

/* Deterministic diagnostic data; no recordings or musical material required. */
static void sample_le(FILE *file, uint32_t value, size_t bytes)
{
    for (size_t i = 0; i < bytes; i++) fputc((value >> (8 * i)) & 255, file);
}

static int sample_fixture(const char *path, unsigned int format, unsigned int bits,
                           unsigned int channels, unsigned int frames)
{
    FILE *file = fopen(path, "wb");
    if (!file) return -1;
    unsigned int align = channels * (bits / 8);
    unsigned int length = frames * align;
    fwrite("RIFF", 1, 4, file); sample_le(file, 46 + length + (length & 1), 4);
    fwrite("WAVEJUNK", 1, 8, file); sample_le(file, 1, 4);
    fputc(42, file); fputc(0, file); /* Odd unknown chunk and its padding. */
    fwrite("fmt ", 1, 4, file); sample_le(file, 16, 4);
    sample_le(file, format, 2); sample_le(file, channels, 2);
    sample_le(file, 8000, 4); sample_le(file, 8000 * align, 4);
    sample_le(file, align, 2); sample_le(file, bits, 2);
    fwrite("data", 1, 4, file); sample_le(file, length, 4);
    for (unsigned int i = 0; i < frames; i++) {
        for (unsigned int ch = 0; ch < channels; ch++) {
            /* channel zero = 0.5, all other channels = 0.25 */
            if (format == 3 && bits == 32) sample_le(file, ch ? 0x3e800000 : 0x3f000000, 4);
            else if (format == 3 && bits == 64) {
                sample_le(file, 0, 4); sample_le(file, ch ? 0x3fd00000 : 0x3fe00000, 4);
            } else sample_le(file, bits == 8 ? (ch ? 160 : 192) : (1u << (bits - (ch ? 3 : 2))), bits / 8);
        }
    }
    if (length & 1) fputc(0, file);
    return fclose(file);
}

#endif
