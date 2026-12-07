# Wii U implementation notes

This document separates code currently present in the development branch from features that still require implementation or real-console verification.

## Current architecture

The Wii U backend is an Aroma `.wps` plugin based on [Sudachi-E/ScreenCapturePlugin](https://github.com/Sudachi-E/ScreenCapturePlugin).

- `src/capture_utils.*`: GX2 framebuffer capture, JPEG encoding, encode worker.
- `src/audio_capture.*`: TV/DRC game-audio buffers and a separate circular GamePad microphone buffer.
- `src/mic_capture.*`: dynamically loads `mic.rpl` and reads GamePad microphone PCM.
- `src/ring_buffer.*`: bounded video frame buffers and detached pending segments.
- `src/avi_writer.*`: batch AVI/MJPEG writer with PCM game audio.
- `src/wav_writer.*`: little-endian mono PCM WAV sidecar writer for microphone audio.
- `src/save_thread.*`: asynchronous segment file writing.
- `src/config.cpp`: Aroma settings, start/stop combos, storage target and microphone opt-in.

## Segmented recording: current behavior

The new-install default enables auto-save on buffer end. The user can select 15, 30 or 45 second segments.

1. Captured MJPEG frames and game audio accumulate in bounded RAM buffers.
2. At a segment boundary, the completed video frame buffer is detached from the live capture buffer.
3. The game-audio data for that segment is snapshotted, and the live game-audio buffers are reset for the next segment.
4. The save thread writes the detached segment to AVI while the encode/capture path continues filling the next segment.
5. AVI files and optional microphone WAV sidecars are written to the selected SD or USB destination.

This removes the previous pause during AVI writing for the auto-save path. It is **not yet a proven unlimited recorder**: it can hold one additional completed segment behind the active save, including that segment's game-audio snapshot. If storage falls behind by more than one segment, footage can still be lost. A larger bounded queue, explicit back-pressure, and dropped-frame reporting are still needed.

The current AVI writer is still a batch writer over a completed segment. It does not yet stream individual AVI chunks directly to disk. File-size-triggered rotation and robust crash recovery also remain to be implemented.

## GamePad microphone: implemented opt-in path

The GamePad microphone is exposed through `mic.rpl`. WUT provides the public header `include/mic/mic.h`. The implementation dynamically loads the module and resolves its exports so the plugin does not statically import the microphone service.

- The Aroma setting is **OFF by default**.
- The plugin does not initialize or open `mic.rpl` unless the user opts in and recording starts.
- Microphone polling happens on the JPEG encode worker, not inside the GX2 capture hook.
- The driver sample rate is queried with `MICGetState(handle, 0, ...)`; 32 kHz is the fallback.
- Samples are copied from the driver's circular buffer after cache invalidation and released with `MICSetDataConsumed`.
- A separate bounded circular PCM16 buffer stores microphone samples. Frame metadata records the microphone write position so each segment can select its corresponding sample range.
- Each saved segment gets a separate mono PCM WAV sidecar named with the same timestamp as its AVI. Game audio remains in the AVI.
- Microphone initialization or read failures must not stop video/game-audio recording.

The buffer and timing code still need real-console validation. The driver buffer layout and sample handling are informed by the [WUT microphone header](https://github.com/devkitPro/wut/blob/master/include/mic/mic.h), the [mic import definition](https://github.com/devkitPro/wut/blob/master/cafe/mic.def), and a [Wii U implementation using dynamic mic.rpl loading](https://github.com/J-Glitch2502/3dii-u/blob/1362db5b514e28fe85690aa7194f6e2a9980bd98/port/wiiu/mic_wiiu.cpp).

## Storage and resolution

- Storage destination is selectable between SD (`fs:/vol/external01`) and USB (`fs:/vol/storage_usb01`).
- Segment duration is configurable to 15/30/45 seconds.
- The inherited capture path tops out at 854x480 and documents instability at that resolution in some games.
- Do not advertise native 720p until a real higher-resolution framebuffer source is demonstrated. Upscaling a smaller capture does not create 720p detail.
- A per-file 2 GiB cap is still required for safe FAT32 compatibility.

## Build

The repository includes a pinned Docker build environment. The GitHub Actions workflow builds the Aroma plugin and uploads `WiiURecorder.wps` as an artifact.

## Acceptance tests still required

- CI build passes with all new source files linked and uploads the Aroma WPS artifact. Real-console validation is still outstanding.
- Fresh install: microphone setting is off and no microphone API is opened.
- Mic disabled: gameplay video and game audio work normally.
- Mic enabled: WAV sidecar contains valid PCM16 audio at the reported sample rate and is aligned with the matching AVI segment.
- Mic unavailable or init fails: video/game-audio capture continues.
- Segment rotation: multiple sequential AVIs are valid, audio stays synchronized, and capture continues during each save.
- Sustained SD and USB recording at each supported resolution and JPEG quality.
- Slow storage or a segment save that exceeds the segment duration is detected without overwriting pending footage.
- Storage full/disconnected: the current file is finalized when possible and the user is notified.
- Validate AVI and WAV output in multiple desktop media players and test on real Wii U hardware before release.
