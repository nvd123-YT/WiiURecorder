# WiiURecorder

WiiURecorder is a Wii U-first homebrew recording project. The initial target is an Aroma plugin that records gameplay video and game audio directly to SD or USB storage. A separate Wii U WUHB converter is planned for a later phase.

> **Current status:** early development, based on [Sudachi-E/ScreenCapturePlugin](https://github.com/Sudachi-E/ScreenCapturePlugin). The current recorder is still a short RAM-buffer capture prototype. Continuous recording and segmented AVI output are not implemented yet. Optional GamePad microphone capture has been added as an experimental separate WAV sidecar and still requires real-console testing. The converter is not implemented yet.

## Wii U scope

- Capture the Wii U TV output, GamePad output, or both.
- Capture game audio.
- Save recordings directly to SD/USB storage.
- Prioritize image quality; allow performance to degrade rather than silently lowering configured quality.
- Record continuously, splitting long sessions into independently finalized AVI/MJPEG files.
- Optional GamePad microphone capture, explicitly enabled by the user and **off by default**. Captured microphone audio is saved as a separate mono PCM WAV sidecar next to the AVI; game audio remains in the AVI.
- A separate WUHB application will later convert recordings to MP4 on the console.

The vWii backend is intentionally out of scope for the first development phase.

## Current prototype

The inherited code currently provides:

- Aroma .wps plugin capture hooks.
- TV/GamePad capture selection.
- JPEG/MJPEG AVI output.
- Game-audio capture into the AVI writer.
- A RAM ring buffer with a short configurable duration.
- Experimental opt-in GamePad microphone capture through dynamically loaded mic.rpl, with a separate PCM WAV sidecar.

It does **not** yet provide unlimited recording. The existing buffer and batch AVI writer need to be replaced/extended for continuous file streaming and safe segment finalization. Microphone capture is experimental and needs hardware verification, including sample timing and long-session behavior.

## Planned recording behavior

1. Start/stop recording with a configurable controller button combination.
2. Stream captured video and game audio to an asynchronous writer rather than accumulating an entire session in RAM.
3. Rotate to a new AVI segment before the FAT32 file-size limit; target a conservative 2 GiB maximum per segment.
4. Finalize each AVI index/header before closing it.
5. Keep recording if microphone initialization fails; game audio/video must not depend on the microphone.
6. Detect storage-full and write failures, show a notification, and close the current segment safely whenever possible.

### Microphone privacy and controls

GamePad microphone capture is a separate opt-in source:

- Disabled by default on every fresh install.
- Enabled only through an explicit Aroma configuration setting.
- Clearly indicated while active.
- Independently initialized and shut down; microphone failure must not stop gameplay recording.
- Stored separately from game-audio capture in the internal pipeline so later MP4 conversion can offer a mix or separate track.

The Wii U mic.rpl interface has a public WUT header, but sample timing and real-console behavior still need validation before enabling capture in a release. See [Wii U implementation notes](docs/WII_U_IMPLEMENTATION.md).

## Build

The project uses the devkitPro Wii U toolchain, WUT, WUPS, WUMS, NotificationModule, and the existing JPEG/TurboJPEG dependencies.

```sh
make
make clean
make DEBUG=1
```

Output: WiiURecorder.wps

Install the plugin at:

sd:/wiiu/environments/aroma/plugins/WiiURecorder.wps

## Upstream and license

This project is based on [Sudachi-E/ScreenCapturePlugin](https://github.com/Sudachi-E/ScreenCapturePlugin), which is GPL-3.0. Preserve the upstream license, copyright notices, and corresponding-source obligations when distributing modified builds.
