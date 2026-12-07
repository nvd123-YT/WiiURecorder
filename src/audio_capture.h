#pragma once

#include <stdint.h>
#include <stddef.h>

enum AudioSource {
    AUDIO_SRC_TV,
    AUDIO_SRC_DRC,
    AUDIO_SRC_MIC,
};

void captureAudioBuffer(AudioSource src, const void *buffer, uint32_t size);
void initAudioCapture();
bool initMicrophoneAudioBuffer();
void stopAudioCapture();
void getAudioData(AudioSource src, const int16_t **data, size_t *numSamples, uint32_t *sampleRate);
uint64_t getAudioWritePos(AudioSource src);
void clearAudioBuffer();
void clearMicrophoneAudioBuffer();
void setMicrophoneSampleRate(uint32_t sampleRate);
bool copyMicrophoneRange(size_t startByte, size_t endByte,
                         int16_t **outSamples, size_t *outSampleCount,
                         uint32_t *outSampleRate);
void destroyAudioCapture();
