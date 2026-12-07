#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

// Writes mono PCM16 microphone samples to a standard RIFF/WAVE file.
bool writeMonoWav(const std::string &path, const int16_t *samples,
                  size_t sampleCount, uint32_t sampleRate);
