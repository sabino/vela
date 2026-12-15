# Opaline media libraries

Opaline uses FFmpeg 8.1.4 for MP4 demuxing, H.264 and AAC decoding and PCM conversion. The ARMv7 build targets Cortex-A9 with NEON and up to two H.264 decoder threads. It links libavformat, libavcodec, libswresample and libavutil statically. SDL2 and libcurl come from the system. No transcoder, FFmpeg network protocol, separate player process or runtime plugin is required.

## Source and distribution

The [upstream source archive](https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz) has SHA-256
`8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac`.
The [detached signature](https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz.asc) was verified against the [FFmpeg release key](https://ffmpeg.org/ffmpeg-devel.asc), fingerprint
`FCF986EA15E6E293A5644F10B4322F04D67658D8`.

This build uses unmodified FFmpeg under LGPL 2.1 or later. The upstream notices and license are in [UPSTREAM-LICENSE.md](UPSTREAM-LICENSE.md) and [COPYING.LGPLv2.1](COPYING.LGPLv2.1). The build leaves GPL-only and nonfree components disabled. The surrounding Opaline application and decoder integration are GPLv3.

For every binary release, supply the matching Opaline source, its license, these scripts, the exact FFmpeg source tarball and the upstream notices alongside the download. Keep those materials available so recipients can rebuild and relink with their own changes. The build retains the verified tarball at the root of the work directory. Never ship the test variant, generated clips or a developer profile.

## Rebuild

Run from the Opaline directory using a private, disk-backed work directory. The script downloads the pinned archive only when absent. A prepopulated, verified archive supports offline builds.

Host prerequisites include Bash, GNU make, tar with xz support, curl, clang, pkg-config and the SDL2 and libcurl development packages. The tests also use Python 3 and a host FFmpeg capable of generating H.264 and AAC. The test encoder is separate from the player.

```sh
work="$HOME/.cache/opaline-codecs"
./ffmpeg/build.sh host "$work"
./test-decoder.sh "$work" host
```

For ARM, use clang, lld and LLVM binutils. Set `ARM_SYSROOT` to the Alpine armhf development tree, including musl CRT objects, libgcc.a, curl and SDL2 headers. Set `CASCADIA_ROOT` to the matching runtime root, with libSDL2-2.0.so.0 and libcurl.so.4 under usr/lib. Set `ARM_RUN` to a QEMU ARM runner that uses that runtime root. Vela supplies a compatible runner in devices/a5/tools/desktop/mini/arm-run. Cross-build and test sequentially.

```sh
./ffmpeg/build.sh arm "$work"
./test-decoder.sh "$work" arm
```

The link wrapper accepts `arm` or `host`, that work directory, and ordinary compiler arguments. For instance, `./ffmpeg/cc arm "$work" -s decoder.c player.c -o opaline` links a front end named player.c. Add other front-end libraries as required. Keep `OPALINE_TEST` undefined for production.

## Decoder contract

Call `op_decoder_configure_device()` after dropping privileges and before starting threads to enable device discovery. Initialize SDL audio and libcurl before opening a session. Poll on the rendering thread using the recommended millisecond delay. Upload a frame before polling again. For `nv12`, use the two NV12 planes and their reported strides. Otherwise use the three IYUV planes. The decoder owns all frame memory. Seek and pause are asynchronous. On Home, pause immediately or close to free the buffers. Close every session, then call `op_decoder_shutdown()` before global SDL and libcurl teardown.

The URL path accepts HTTPS on googlevideo.com or its subdomains, with normal hostname and certificate verification. It checks each redirect before following it. The player asks for an initial 64 KiB range and uses two 192 KiB buffers per track during playback. The video track alone can grow to two 384 KiB buffers for HD. It refuses oversized responses. Signed URLs stay in memory. The callback path takes exact track lengths and requests at most 192 KiB of the reconstructed MP4 byte stream per read. Its provider owns any network policy and must check the cancellation predicate while waiting. Seeking in fragmented MP4 requires an index the demuxer can use.

The player accepts H.264 picture sizes through 1920 × 1080, including portrait, with a separate allowance for coded padding. Limits include 24 hours, 8 GiB per track, stereo audio and one second of ordinary PCM prebuffering. Software decoding uses two threads and a three-picture queue for HD, or one thread and five pictures for SD. The optional VXD path queues two pictures for presentation and can share the decoded buffer with the hardware scaler. Split video quality changes reuse the audio device and request pool. The ARM uploader filters oversized YUV planes before upload only when the fitted picture occupies half the original width and height or less. A second slot permits switching while the previous worker releases resources. There is no HLS, VP9, Opus or DRM path.

The test-only transport permits local fixtures and a loopback range server. The checks cover playback with a dummy SDL audio device, split and combined files, callback ownership, seeking, invalid redirects and offsets, and a blocked request cancelled during teardown. QEMU timings measure the test environment. Final rendering speed and physical speaker latency require a device check.
