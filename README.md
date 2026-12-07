# WiiURecorder

WiiURecorder is a Wii U-first homebrew recording project. The initial target is an Aroma plugin that records gameplay video and game audio directly to SD or USB storage. A separate Wii U WUHB converter is planned for a later phase.

> **Current status:** early development, based on [Sudachi-E/ScreenCapturePlugin](https://github.com/Sudachi-E/ScreenCapturePlugin). The development branch now has segmented auto-save that keeps the next segment capturing while the previous segment is written, plus optional GamePad microphone WAV sidecars. The Wii U CI build passes and uploads a WPS artifact; real-console recording and microphone tests are still outstanding. The MP4 converter is not implemented yet.

## Wii U scope

- Capture the Wii U TV output, GamePad output, or both.
- Capture game audio.
- Save recordings directly to selectable SD or USB storage.
- Prioritize image quality; allow performance to degrade rather than silently lowering configured quality.
- Record continuously by rotating the capture buffer into independently finalized AVI/MJPEG segments while the next segment continues capturing.
- Optional GamePad microphone capture, explicitly enabled by the user and **off by default**. Captured microphone audio is saved as a separate mono PCM WAV sidecar next to the AVI; game audio remains in the AVI.
- A separate WUHB application will later convert recordings to MP4 on the console.

The vWii backend is intentionally out of scope for the first development phase.

## Current prototype

The current development branch provides:

- Aroma .wps plugin capture hooks.
- TV/GamePad capture selection.
- JPEG/MJPEG AVI output.
- Game-audio capture into the AVI writer.
- A RAM ring buffer with a short configurable duration.
- Experimental opt-in GamePad microphone capture through dynamically loaded mic.rpl, with a separate PCM WAV sidecar.

**This is not yet a proven unlimited recorder.** It uses bounded RAM buffers for each segment, then writes the detached segment to AVI while the next segment is captured. If storage falls behind, the recorder can queue one additional completed segment while the previous AVI is being written. If it falls behind by more than that one-segment backlog, footage can still be lost. A larger bounded queue, explicit back-pressure, and sustained-throughput testing remain necessary before calling it reliable for long sessions. Microphone capture is experimental and needs hardware verification, including sample timing, WAV synchronization, and long-session behavior.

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
git clone --depth 1 https://github.com/Maschell/StreamingPluginWiiU.git vendor/StreamingPluginWiiU
make
make clean
make DEBUG=1
```

The repository also includes a Dockerfile for a reproducible Wii U toolchain environment:

```sh
docker build -t wiiurecorder-builder .
docker run --rm -v "$PWD:/project" -w /project wiiurecorder-builder make
```

Output: `WiiURecorder.wps`. GitHub Actions builds the plugin in the pinned container and uploads the WPS artifact.

Install the plugin at:

sd:/wiiu/environments/aroma/plugins/WiiURecorder.wps

## Upstream and license

This project is based on [Sudachi-E/ScreenCapturePlugin](https://github.com/Sudachi-E/ScreenCapturePlugin), which is GPL-3.0. Preserve the upstream license, copyright notices, and corresponding-source obligations when distributing modified builds.
