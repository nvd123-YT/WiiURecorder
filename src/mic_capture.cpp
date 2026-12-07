#include "mic_capture.h"
#include "audio_capture.h"
#include "retain_vars.hpp"

#include <coreinit/cache.h>
#include <coreinit/debug.h>
#include <coreinit/dynload.h>
#include <mic/mic.h>
#include <malloc.h>
#include <string.h>
#include <algorithm>

namespace {
constexpr uint32_t MIC_SAMPLE_CAPACITY = 0x2800;
constexpr uint32_t MIC_FALLBACK_RATE = 32000;

OSDynLoad_Module sMicModule = nullptr;
MICWorkMemory sMicWork = {};
MICHandle sMicHandle = -1;
bool sMicOpened = false;
bool sMicModuleLoaded = false;
uint32_t sMicSampleRate = MIC_FALLBACK_RATE;

decltype(&MICInit) sMICInit = nullptr;
decltype(&MICOpen) sMICOpen = nullptr;
decltype(&MICGetState) sMICGetState = nullptr;
decltype(&MICGetStatus) sMICGetStatus = nullptr;
decltype(&MICSetDataConsumed) sMICSetDataConsumed = nullptr;
decltype(&MICClose) sMICClose = nullptr;
decltype(&MICUninit) sMICUninit = nullptr;

bool loadMicModule() {
    if (sMicModuleLoaded) return true;
    if (OSDynLoad_Acquire("mic.rpl", &sMicModule) != OS_DYNLOAD_OK) {
        OSReport("[WiiURecorder] mic.rpl is unavailable\n");
        return false;
    }

    struct Export {
        const char *name;
        void **target;
    };
    Export exports[] = {
        {"MICInit", reinterpret_cast<void **>(&sMICInit)},
        {"MICOpen", reinterpret_cast<void **>(&sMICOpen)},
        {"MICGetState", reinterpret_cast<void **>(&sMICGetState)},
        {"MICGetStatus", reinterpret_cast<void **>(&sMICGetStatus)},
        {"MICSetDataConsumed", reinterpret_cast<void **>(&sMICSetDataConsumed)},
        {"MICClose", reinterpret_cast<void **>(&sMICClose)},
        {"MICUninit", reinterpret_cast<void **>(&sMICUninit)},
    };

    for (const auto &entry : exports) {
        if (OSDynLoad_FindExport(sMicModule, OS_DYNLOAD_EXPORT_FUNC,
                                 entry.name, entry.target) != OS_DYNLOAD_OK ||
            !*entry.target) {
            OSReport("[WiiURecorder] mic.rpl export missing: %s\n", entry.name);
            return false;
        }
    }
    sMicModuleLoaded = true;
    return true;
}
}

bool startMicrophoneCapture() {
    if (sMicOpened) return true;
    if (!loadMicModule()) return false;
    if (!initMicrophoneAudioBuffer()) return false;

    sMicWork.sampleMaxCount = MIC_SAMPLE_CAPACITY;
    sMicWork.sampleBuffer = memalign(0x40, MIC_SAMPLE_CAPACITY * sizeof(int16_t));
    if (!sMicWork.sampleBuffer) {
        OSReport("[WiiURecorder] microphone work-buffer allocation failed\n");
        return false;
    }
    memset(sMicWork.sampleBuffer, 0, MIC_SAMPLE_CAPACITY * sizeof(int16_t));

    MICError error = MIC_ERROR_INIT;
    sMicHandle = sMICInit(MIC_INSTANCE_0, 0, &sMicWork, &error);
    if (error != MIC_ERROR_OK || sMicHandle < 0) {
        OSReport("[WiiURecorder] MICInit failed: %d\n", (int)error);
        free(sMicWork.sampleBuffer);
        sMicWork.sampleBuffer = nullptr;
        sMicHandle = -1;
        return false;
    }

    error = sMICOpen(sMicHandle);
    if (error != MIC_ERROR_OK) {
        OSReport("[WiiURecorder] MICOpen failed: %d\n", (int)error);
        sMICUninit(sMicHandle);
        sMicHandle = -1;
        free(sMicWork.sampleBuffer);
        sMicWork.sampleBuffer = nullptr;
        return false;
    }

    sMicOpened = true;
    sMicSampleRate = MIC_FALLBACK_RATE;
    uint32_t reportedRate = 0;
    if (sMICGetState(sMicHandle, 0, &reportedRate) == MIC_ERROR_OK &&
        reportedRate >= 8000 && reportedRate <= 96000) {
        sMicSampleRate = reportedRate;
    }

    // Discard any stale samples left by a previous open.
    MICStatus status = {};
    if (sMICGetStatus(sMicHandle, &status) == MIC_ERROR_OK &&
        status.availableData > 0) {
        sMICSetDataConsumed(sMicHandle,
            std::min(status.availableData, (int)MIC_SAMPLE_CAPACITY));
    }

    setMicrophoneSampleRate(sMicSampleRate);
    OSReport("[WiiURecorder] GamePad microphone active at %u Hz\n", sMicSampleRate);
    return true;
}

void captureMicrophoneFrame() {
    if (!sMicOpened || !sMicWork.sampleBuffer) return;

    MICStatus status = {};
    if (sMICGetStatus(sMicHandle, &status) != MIC_ERROR_OK ||
        status.availableData <= 0 || status.bufferPos < 0 ||
        (uint32_t)status.bufferPos >= MIC_SAMPLE_CAPACITY) {
        return;
    }

    uint32_t available = std::min((uint32_t)status.availableData,
                                  MIC_SAMPLE_CAPACITY);
    DCInvalidateRange(sMicWork.sampleBuffer,
                      MIC_SAMPLE_CAPACITY * sizeof(int16_t));

    // The driver exposes a circular mono PCM16 sample buffer. Copy it before
    // releasing samples back to mic.rpl; the audio buffer owns its own copy.
    static int16_t samples[MIC_SAMPLE_CAPACITY];
    const int16_t *source = (const int16_t *)sMicWork.sampleBuffer;
    uint32_t start = (uint32_t)status.bufferPos;
    uint32_t first = std::min(available, MIC_SAMPLE_CAPACITY - start);
    memcpy(samples, source + start, first * sizeof(int16_t));
    if (first < available) {
        memcpy(samples + first, source, (available - first) * sizeof(int16_t));
    }

    if (sMICSetDataConsumed(sMicHandle, (int)available) != MIC_ERROR_OK) {
        OSReport("[WiiURecorder] microphone sample-consumption failed\n");
        return;
    }
    captureAudioBuffer(AUDIO_SRC_MIC, samples, available * sizeof(int16_t));
}

void stopMicrophoneCapture() {
    if (sMicOpened) {
        sMICClose(sMicHandle);
        sMicOpened = false;
    }
    if (sMicHandle >= 0) {
        sMICUninit(sMicHandle);
        sMicHandle = -1;
    }
    if (sMicWork.sampleBuffer) {
        free(sMicWork.sampleBuffer);
        sMicWork.sampleBuffer = nullptr;
    }
}

bool isMicrophoneCaptureActive() {
    return sMicOpened;
}
