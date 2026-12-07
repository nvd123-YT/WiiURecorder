#include "audio_capture.h"
#include "common.h"
#include "retain_vars.hpp"
#include <coreinit/debug.h>
#include <coreinit/memory.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/cache.h>
#include <coreinit/mutex.h>
#include <malloc.h>

#define AUDIO_LOG(FMT, ARGS...) OSReport("[AudioCapture] " FMT "\n", ##ARGS)

struct AudioBuf {
    int16_t        *buf     = nullptr;
    size_t          capacity = 0;
    volatile size_t writePos = 0;
};

static AudioBuf sAudio[3];
static uint32_t sMicSampleRate = 32000;
static OSMutex sMicBufferMutex;
static bool sMicMutexInitialized = false;

static AudioBuf *bufFor(AudioSource src) {
    if (src == AUDIO_SRC_TV) return &sAudio[0];
    if (src == AUDIO_SRC_MIC) return &sAudio[2];
    return &sAudio[1];
}

bool initMicrophoneAudioBuffer() {
    if (!sMicMutexInitialized) {
        OSInitMutex(&sMicBufferMutex);
        sMicMutexInitialized = true;
    }
    uint32_t secs = (uint32_t)gRingBufferSeconds;
    if (secs < 30) secs = 30;
    const size_t requiredBytes = (size_t)48000 * 4 * secs * 2;
    AudioBuf *ab = &sAudio[2];
    if (!ab->buf || ab->capacity < requiredBytes) {
        if (ab->buf) {
            MEMFreeToDefaultHeap(ab->buf);
            ab->buf = nullptr;
        }
        ab->buf = (int16_t *)MEMAllocFromDefaultHeapEx(requiredBytes, 0x40);
        if (!ab->buf) {
            ab->capacity = 0;
            AUDIO_LOG("microphone buffer allocation failed (%u bytes)!\\n",
                      (uint32_t)requiredBytes);
            return false;
        }
        ab->capacity = requiredBytes;
    }
    OSLockMutex(&sMicBufferMutex);
    memset(ab->buf, 0, ab->capacity);
    ab->writePos = 0;
    OSUnlockMutex(&sMicBufferMutex);
    return true;
}

void initAudioCapture() {
    AUDIO_LOG("initAudioCapture()\\n");
    if (!sMicMutexInitialized) {
        OSInitMutex(&sMicBufferMutex);
        sMicMutexInitialized = true;
    }
    uint32_t secs = (uint32_t)gRingBufferSeconds;
    if (secs < 30) secs = 30;
    const size_t bufSize = (size_t)48000 * 4 * secs;

    for (int i = 0; i < 2; i++) {
        AudioBuf *ab = &sAudio[i];
        if (!ab->buf || ab->capacity < bufSize) {
            if (ab->buf) {
                MEMFreeToDefaultHeap(ab->buf);
                ab->buf = nullptr;
            }
            ab->buf = (int16_t *)MEMAllocFromDefaultHeapEx(bufSize, 0x40);
            if (!ab->buf) {
                AUDIO_LOG("game-audio buffer %d allocation failed (%u bytes)!\\n",
                          i, (uint32_t)bufSize);
                ab->capacity = 0;
                continue;
            }
            memset(ab->buf, 0, bufSize);
            ab->capacity = bufSize;
        }
        ab->writePos = 0;
    }

    if (gMicEnabled) {
        initMicrophoneAudioBuffer();
    } else if (sAudio[2].buf) {
        clearMicrophoneAudioBuffer();
    }
}

void captureAudioBuffer(AudioSource src, const void *buffer, uint32_t size) {
    AudioBuf *ab = bufFor(src);
    if (!ab->buf || !buffer || size == 0) {
        { static uint32_t t = 0; if ((++t % 60) == 1) AUDIO_LOG("DROP src=%d: no buf/buf=%p/size=%u\n", (int)src, (void*)ab->buf, size); }
        return;
    }
    if (size > 64 * 1024) {
        { static uint32_t t = 0; if ((++t % 60) == 1) AUDIO_LOG("DROP src=%d: size %u > 64K\n", (int)src, size); }
        return;
    }

    if (src == AUDIO_SRC_MIC) {
        OSLockMutex(&sMicBufferMutex);
        size_t w = ab->writePos;
        size_t pos = w % ab->capacity;
        size_t first = size;
        if (first > ab->capacity - pos) first = ab->capacity - pos;
        memcpy((uint8_t *)ab->buf + pos, buffer, first);
        if (first < size) memcpy(ab->buf, (const uint8_t *)buffer + first, size - first);
        OSMemoryBarrier();
        ab->writePos = w + size;
        OSUnlockMutex(&sMicBufferMutex);
        return;
    }

    size_t w = ab->writePos;
    if (w + size > ab->capacity) {
        { static uint32_t t = 0; if ((++t % 60) == 1) AUDIO_LOG("DROP src=%d: w=%u + size=%u > cap=%u\n", (int)src, (uint32_t)w, size, (uint32_t)ab->capacity); }
        return;
    }

    { static uint32_t t = 0; if ((++t % 60) == 1) AUDIO_LOG("CAPTURE src=%d size=%u w=%u cap=%u\n", (int)src, size, (uint32_t)w, (uint32_t)ab->capacity); }

    memcpy((uint8_t *)ab->buf + w, buffer, size);
    OSMemoryBarrier();
    ab->writePos = w + size;
}

void stopAudioCapture() {
    OSMemoryBarrier();
}

void getAudioData(AudioSource src, const int16_t **data, size_t *numSamples, uint32_t *sampleRate) {
    AudioBuf *ab = bufFor(src);
    size_t bytes = ab->writePos;
    if (data)       *data       = ab->buf;
    if (numSamples) *numSamples = bytes / sizeof(int16_t);
    if (sampleRate) *sampleRate = (src == AUDIO_SRC_MIC) ? sMicSampleRate : 48000;
    AUDIO_LOG("getAudioData(src=%d): %u bytes, %u samples\n",
              (int)src, (uint32_t)bytes, (uint32_t)(bytes / sizeof(int16_t)));
}

uint64_t getAudioWritePos(AudioSource src) {
    OSMemoryBarrier();
    return (uint64_t)bufFor(src)->writePos;
}

void clearAudioBuffer() {
    for (int i = 0; i < 2; i++) {
        AudioBuf *ab = &sAudio[i];
        ab->writePos = 0;
        if (ab->buf) memset(ab->buf, 0, ab->capacity);
    }
}

void setMicrophoneSampleRate(uint32_t sampleRate) {
    if (sampleRate >= 8000 && sampleRate <= 96000) sMicSampleRate = sampleRate;
}

void clearMicrophoneAudioBuffer() {
    AudioBuf *ab = &sAudio[2];
    OSLockMutex(&sMicBufferMutex);
    ab->writePos = 0;
    if (ab->buf) memset(ab->buf, 0, ab->capacity);
    OSUnlockMutex(&sMicBufferMutex);
}

bool copyMicrophoneRange(size_t startByte, size_t endByte,
                         int16_t **outSamples, size_t *outSampleCount,
                         uint32_t *outSampleRate) {
    if (!outSamples || !outSampleCount) return false;
    *outSamples = nullptr;
    *outSampleCount = 0;
    if (outSampleRate) *outSampleRate = sMicSampleRate;

    AudioBuf *ab = &sAudio[2];
    if (!ab->buf || endByte <= startByte || ((endByte - startByte) & 1)) return false;

    OSLockMutex(&sMicBufferMutex);
    const size_t writePos = ab->writePos;
    const size_t length = endByte - startByte;
    const size_t oldestRetained = writePos > ab->capacity ? writePos - ab->capacity : 0;
    if (startByte < oldestRetained || endByte > writePos || length > ab->capacity) {
        OSUnlockMutex(&sMicBufferMutex);
        return false;
    }

    int16_t *copy = (int16_t *)malloc(length);
    if (!copy) {
        OSUnlockMutex(&sMicBufferMutex);
        return false;
    }
    const size_t pos = startByte % ab->capacity;
    size_t first = length;
    if (first > ab->capacity - pos) first = ab->capacity - pos;
    memcpy(copy, (uint8_t *)ab->buf + pos, first);
    if (first < length) memcpy((uint8_t *)copy + first, ab->buf, length - first);
    OSUnlockMutex(&sMicBufferMutex);

    *outSamples = copy;
    *outSampleCount = length / sizeof(int16_t);
    return true;
}

void destroyAudioCapture() {
    for (int i = 0; i < 3; i++) {
        AudioBuf *ab = &sAudio[i];
        ab->capacity = 0;
        ab->writePos = 0;
        if (ab->buf) { MEMFreeToDefaultHeap(ab->buf); ab->buf = nullptr; }
    }
}
