# Wii U implementation notes

This document records the technical plan for the Wii U-first phase. It deliberately distinguishes verified inherited functionality from work that still needs implementation and console testing.

## Baseline audit

The inherited source currently has these relevant components:

- src/capture_utils.*: video capture/encoding path.
- src/audio_capture.*: game audio buffers for TV and GamePad/DRC sources.
- src/avi_writer.*: batch AVI/MJPEG writer with PCM audio support.
- src/ring_buffer.*: in-memory frame ring buffer.
- src/save_thread.*: background save path.
- src/config.cpp: Aroma configuration and button-combo settings.

The current design is a replay-buffer recorder: frames and audio are accumulated in RAM and written to AVI when the user requests a save. It is not a continuous recorder.

## Continuous AVI recording design

The recording path should become a producer/consumer pipeline:

1. Capture hooks enqueue encoded MJPEG frames and timestamped PCM audio packets.
2. A bounded queue transfers ownership to a dedicated storage writer thread.
3. The writer emits interleaved AVI chunks and maintains the index as it writes.
4. Segment rotation begins before 2 GiB, leaving headroom for AVI headers/indexes and filesystem differences.
5. Each segment is finalized (RIFF size, stream lengths, and index) before the next segment is opened.
6. On storage errors, stop accepting new packets, finalize the current segment if possible, and report the failure without crashing the game.

The queue must be bounded. If storage cannot keep up, expose dropped-frame/audio counters and report the condition; never allow unbounded memory growth. Test sustained write speed on both SD and USB and across capture resolutions before setting defaults.

## GamePad microphone: opt-in only

The Wii U GamePad microphone is exposed through mic.rpl. WUT already ships the public header include/mic/mic.h and the mic import definition. However, another Wii U implementation explicitly loads mic.rpl with OSDynLoad rather than statically importing it, noting that static import caused a hang before main in its build. For this plugin, use a small dynamic-loading adapter unless testing proves static imports safe. The published interface describes these functions:

- MICInit
- MICOpen
- MICGetState / MICSetState
- MICGetStatus
- MICSetDataConsumed
- MICClose
- MICUninit

The documented work-memory structure contains a sample count and a 0x40-aligned sample buffer; the documented minimum sample capacity is 0x2800. The status structure reports state, available data, and buffer position.

**Do not guess the sample format, channel count, or buffer-consumption semantics.** WUT's header confirms the ABI layout, 0x40 alignment requirement, and minimum 0x2800-sample buffer. A separate open-source Wii U implementation reads the rate through MICGetState(handle, 0, ...), using 32 kHz as a fallback, invalidates the sample-buffer cache before reading, and advances the ring with MICSetDataConsumed. Treat that as a research lead, not a substitute for verifying timing and audio quality on hardware. Keep mic.rpl behind a dynamic-loading adapter and validate all required exports.

Implementation requirements:

- Add a persistent "Record GamePad Microphone" setting with a default of false.
- Do not call MICInit or MICOpen unless the user explicitly enables the setting and starts recording.
- Read microphone data on a worker path; do not block video capture hooks on mic reads or storage writes.
- Keep microphone PCM in a separate stream from TV/DRC game audio until the AVI muxing design is validated.
- Show a clear active indicator/notification while the mic is open.
- On mic errors, close/uninitialize the mic cleanly and continue recording game video/audio.
- Stop and release the mic on recording stop, title exit, plugin deinitialization, or foreground loss as appropriate.
- Persist the opt-in setting, but never silently turn it on due to a default/config migration.

The microphone feature is not implemented yet. Useful references are the [WUT mic header](https://github.com/devkitPro/wut/blob/master/include/mic/mic.h), the [mic import definition](https://github.com/devkitPro/wut/blob/master/cafe/mic.def), and a [Wii U implementation that dynamically loads mic.rpl](https://github.com/J-Glitch2502/3dii-u/blob/1362db5b514e28fe85690aa7194f6e2a9980bd98/port/wiiu/mic_wiiu.cpp). These provide a concrete route for the next phase, but do not prove that this plugin can safely capture microphone samples or keep them synchronized with the current replay-buffer clips. Microphone audio should be wired into the continuous recorder's timestamped packet pipeline, rather than bolted onto the existing unsynchronized save path.

## Resolution and quality

The upstream README documents 854x480 as its highest available capture size and warns that it can fail or crash in some games. Do not advertise 720p capture until a higher-resolution framebuffer path is demonstrated. Upscaling a lower-resolution capture is not native 720p detail.

## Acceptance tests

- Fresh install: microphone option is off and no microphone API is opened.
- Mic disabled: game audio/video recording works as before.
- Mic enabled: GamePad mic samples are captured with correct timing and no hook stalls.
- Mic unavailable or init fails: game audio/video recording continues.
- Long recording: continuous segment rotation, valid AVI indexes, synchronized audio, and bounded memory.
- Storage full/disconnected: clean error handling; no uncontrolled memory growth or plugin crash.
- Test SD and USB separately, including FAT32 and exFAT where supported by the Wii U filesystem stack.
- Validate output in multiple desktop media players before treating a build as release-ready.
