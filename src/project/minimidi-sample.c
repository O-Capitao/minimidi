#include "project/minimidi-sample.h"
#include "common/minimidi-log.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bound each input and processed buffer to 256 MiB. No callback uses this loader. */
#define MM_SAMPLE_MAX_BYTES (256u * 1024u * 1024u)

static uint32_t read_le(const unsigned char *bytes, size_t count)
{
    uint32_t value = 0;
    for (size_t i = 0; i < count; i++) value |= (uint32_t)bytes[i] << (8 * i);
    return value;
}

static double decode(const unsigned char *bytes, unsigned int bits, unsigned int format)
{
    if (format == 3) {
        if (bits == 32) {
            uint32_t word = read_le(bytes, 4);
            float value;
            memcpy(&value, &word, sizeof(value));
            return value;
        }
        uint64_t word = (uint64_t)read_le(bytes, 4) | ((uint64_t)read_le(bytes + 4, 4) << 32);
        double value;
        memcpy(&value, &word, sizeof(value));
        return value;
    }
    uint32_t value = read_le(bytes, bits / 8);
    if (bits == 8) return ((double)value - 128) / 128;
    double signed_value = value;
    if (value & (1u << (bits - 1))) signed_value -= ldexp(1.0, (int)bits);
    return signed_value / ldexp(1.0, (int)bits - 1);
}

static double fade(double value, MM_FadeCurve curve)
{
    if (curve == MM_FADE_LOG) return log1p(9 * value) / log(10);
    if (curve == MM_FADE_EXP) return (pow(10, value) - 1) / 9;
    return value;
}

int MM_Sample_load(MM_Sample *result, const MM_File_Sample *config,
                   unsigned int output_rate)
{
    unsigned char header[16], fmt[16];
    unsigned char *raw = NULL;
    float *mono = NULL, *processed = NULL;
    long data_offset = 0;
    uint32_t data_bytes = 0, rate = 0;
    unsigned int format = 0, channels = 0, bits = 0, align = 0;
    bool saw_fmt = false, saw_data = false;
    FILE *stream = NULL;
    if (!result || !config || !config->resolved_sample_path || !output_rate) return -1;
    memset(result, 0, sizeof(*result));
    stream = fopen(config->resolved_sample_path, "rb");
    if (!stream) goto error;
    if (fseek(stream, 0, SEEK_END)) goto error;
    long file_size = ftell(stream);
    if (file_size < 12 || fseek(stream, 0, SEEK_SET)
        || fread(header, 1, 12, stream) != 12 || memcmp(header, "RIFF", 4)
        || memcmp(header + 8, "WAVE", 4)) goto error;
    uint64_t end = (uint64_t)read_le(header + 4, 4) + 8;
    if (end > (uint64_t)file_size || end < 12) goto error;
    uint64_t offset = 12;
    while (offset < end) {
        if (end - offset < 8 || fread(header, 1, 8, stream) != 8) goto error;
        uint32_t length = read_le(header + 4, 4);
        uint64_t next = offset + 8 + length + (length & 1u);
        if (next > end) goto error;
        if (memcmp(header, "fmt ", 4) == 0) {
            if (saw_fmt || length < 16 || fread(fmt, 1, 16, stream) != 16) goto error;
            saw_fmt = true;
            format = read_le(fmt, 2);
            channels = read_le(fmt + 2, 2);
            rate = read_le(fmt + 4, 4);
            align = read_le(fmt + 12, 2);
            bits = read_le(fmt + 14, 2);
            if (!channels || channels > 8 || !rate || rate > 384000
                || !((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32))
                  || (format == 3 && (bits == 32 || bits == 64)))
                || align != channels * (bits / 8)
                || read_le(fmt + 8, 4) != rate * align) goto error;
        } else if (memcmp(header, "data", 4) == 0) {
            if (saw_data || !length || length > MM_SAMPLE_MAX_BYTES) goto error;
            saw_data = true;
            data_bytes = length;
            data_offset = (long)(offset + 8);
        }
        if (fseek(stream, (long)next, SEEK_SET)) goto error;
        offset = next;
    }
    if (!saw_fmt || !saw_data || data_bytes % align) goto error;
    size_t n_frames = data_bytes / align;
    if (n_frames > MM_SAMPLE_MAX_BYTES / sizeof(*mono)) goto error;
    raw = malloc(data_bytes);
    mono = malloc(n_frames * sizeof(*mono));
    if (!raw || !mono || fseek(stream, data_offset, SEEK_SET)
        || fread(raw, 1, data_bytes, stream) != data_bytes) goto error;
    for (size_t i = 0; i < n_frames; i++) {
        double sum = 0;
        for (size_t ch = 0; ch < channels; ch++) {
            double value = decode(raw + i * align + ch * (bits / 8), bits, format);
            if (!isfinite(value) || fabs(value) > 1) goto error;
            sum += value;
        }
        mono[i] = (float)(sum / channels);
    }
    double start_count = floor(config->trim_start_ms * rate / 1000);
    double end_count = floor(config->trim_end_ms * rate / 1000);
    if (!isfinite(start_count) || !isfinite(end_count) || start_count < 0 || end_count < 0
        || start_count + end_count >= n_frames) goto error;
    size_t start = (size_t)start_count;
    size_t retained = n_frames - start - (size_t)end_count;
    double step = (double)rate / output_rate * pow(2, config->semitones_shift / 12);
    double count = ceil(retained / step);
    if (!isfinite(count) || count < 1 || count > MM_SAMPLE_MAX_BYTES / sizeof(*processed)) goto error;
    size_t output_count = (size_t)count;
    processed = malloc(output_count * sizeof(*processed));
    if (!processed) goto error;
    double fade_in = fmin(output_count, config->fade_in_ms * output_rate / 1000);
    double fade_out = fmin(output_count, config->fade_out_ms * output_rate / 1000);
    for (size_t i = 0; i < output_count; i++) {
        double position = fmin(i * step, (double)(retained - 1));
        size_t index = (size_t)position;
        size_t next = index + 1 < retained ? index + 1 : index;
        double fraction = position - index;
        double value = mono[start + index] * (1 - fraction) + mono[start + next] * fraction;
        if (fade_in > 0) value *= fade(fmin(1, i / fmax(1, fade_in - 1)), config->fade_curve);
        if (fade_out > 0) value *= fade(fmin(1, (output_count - 1 - i) / fmax(1, fade_out - 1)), config->fade_curve);
        processed[i] = (float)value;
    }
    result->file = config;
    result->frames = processed;
    result->n_frames = output_count;
    free(mono);
    free(raw);
    fclose(stream);
    return 0;
error:
    fprintf(stderr, "%s: cannot load/process WAV sample\n", config->resolved_sample_path);
    log_error("%s: cannot load/process WAV sample", config->resolved_sample_path);
    free(processed);
    free(mono);
    free(raw);
    if (stream) fclose(stream);
    return -1;
}
