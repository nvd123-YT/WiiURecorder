#include "wav_writer.h"
#include <stdio.h>

static bool writeU16(FILE *file, uint16_t value) {
    const unsigned char b[2] = {(unsigned char)value, (unsigned char)(value >> 8)};
    return fwrite(b, 1, sizeof(b), file) == sizeof(b);
}
static bool writeU32(FILE *file, uint32_t value) {
    const unsigned char b[4] = {(unsigned char)value, (unsigned char)(value >> 8),
        (unsigned char)(value >> 16), (unsigned char)(value >> 24)};
    return fwrite(b, 1, sizeof(b), file) == sizeof(b);
}

bool writeMonoWav(const std::string &path, const int16_t *samples,
                  size_t sampleCount, uint32_t sampleRate) {
    if (!samples || sampleCount == 0 || sampleRate == 0 ||
        sampleCount > (0xFFFFFFFFu - 36u) / sizeof(int16_t)) return false;

    const uint32_t dataBytes = (uint32_t)(sampleCount * sizeof(int16_t));
    FILE *file = fopen(path.c_str(), "wb");
    if (!file) return false;

    bool ok = fwrite("RIFF", 1, 4, file) == 4 &&
        writeU32(file, 36u + dataBytes) &&
        fwrite("WAVEfmt ", 1, 8, file) == 8 &&
        writeU32(file, 16) && writeU16(file, 1) && writeU16(file, 1) &&
        writeU32(file, sampleRate) && writeU32(file, sampleRate * 2u) &&
        writeU16(file, 2) && writeU16(file, 16) &&
        fwrite("data", 1, 4, file) == 4 && writeU32(file, dataBytes);

    if (ok) {
        unsigned char block[4096];
        size_t offset = 0;
        while (offset < sampleCount && ok) {
            size_t count = sampleCount - offset;
            if (count > sizeof(block) / 2) count = sizeof(block) / 2;
            for (size_t i = 0; i < count; ++i) {
                uint16_t value = (uint16_t)samples[offset + i];
                block[i * 2] = (unsigned char)(value & 0xFF);
                block[i * 2 + 1] = (unsigned char)(value >> 8);
            }
            ok = fwrite(block, 2, count, file) == count;
            offset += count;
        }
    }
    if (fclose(file) != 0) ok = false;
    if (!ok) remove(path.c_str());
    return ok;
}
