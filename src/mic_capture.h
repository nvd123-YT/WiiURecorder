#pragma once

// GamePad microphone capture. This module dynamically loads mic.rpl so the
// recorder does not acquire a hard dependency on the microphone service.
bool startMicrophoneCapture();
void captureMicrophoneFrame();
void stopMicrophoneCapture();
bool isMicrophoneCaptureActive();
