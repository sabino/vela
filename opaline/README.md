# YouTube player for Vela

A native, signed-out YouTube player for Cascadia Linux. This separate GPLv3 program ports the small-screen layout and the public playback path of [Opaline Legacy](https://github.com/Joeviocoe/Opaline) and our iOS 9 Red edition. See [attribution and licenses](NOTICE.md).

Open **YouTube** on Home or find **YouTube** in App Store. Use the search field for keywords, a video link or a video ID. Home opens a set of topic searches, starting with open films. The results and suggested videos come directly from YouTube.

* In portrait the player sits above the title, channel and related videos. Landscape places the recommendations beside the player.
* Tap the picture to reveal the controls. Double-tap its left or right edge for ten seconds back or forward. Drag across the time bar to scrub. The corner control fills the window and preserves the picture’s proportions.
* Tap the downward chevron to keep watching in a small player while browsing. Touch and hold a video to add it to the queue, save its link or open the channel.
* **Following** and **Library** are local to this app. Save keeps a link. Media still needs an internet connection. The library keeps up to 64 saved videos, 64 recent positions and 32 channels. The settings sheet offers Autoplay, Pause watch history, Clear watch history and an optional six-digit app lock.
* With a keyboard use Space or K to pause, J or L to seek, M to mute, F for full screen, 0–9 for tenths, / for Search and Escape to dismiss.
* Going Home stops decoding, releases the stream and drops thumbnail and rendering caches. Return and tap Play to resume. No server or player stays active after closing the app.

## Design and limits

One window, one network worker, one active video decoder. The GPU moves cached rows as the user scrolls. Text and images are laid out again only when a row changes or enters the cache. The player queues at most five pictures for presentation, or two in hardware mode. Codec reference images and device buffers are separate. Each track uses two short read-ahead buffers. The audio queue and thumbnail cache are bounded. The launcher uses the system app registry and keeps the last app preview only in RAM. App lock and Search suppress that preview. App lock uses a salted passcode verifier and rate limiting. It protects the screen and leaves the library file unencrypted.

The compact FFmpeg build reads H.264 and AAC in MP4. Auto favors normal-rate video up to 720p. Quality offers compatible streams through 1080p. Some videos expose only VP9 or AV1 at high resolution. A 60 fps source can use a reduced set of pictures on the A5. The player changes to a smaller stream if decoded video consistently falls behind audio, retaining the preferred limit for the next video. Switching can briefly pause playback. YouTube can change the response format or availability at any time. Live streams, DRM, Google account sync, purchases, offline downloads, comments, Shorts mode and cast controls are outside this version.

### Hardware video

On the P105, SGX renders the interface. The separate VXD390 can decode H.264 when an [appropriate kernel and firmware](../kernel/BUILD.md) are present. Tap **Quality** after playback starts to see which decoder is supplying frames. The original kernel uses the software decoder.

The optional hardware path uses the installed GStreamer app, video parser and V4L2 stateless decoder plugins. The same FFmpeg reader supplies compressed samples. The pipeline receives no URL, browser data or account credentials. When possible, the M2 scaler fits large frames to the 1024-pixel screen using shared DMA buffers. For 48, 50 or 60 fps material the player presents alternate frames at 24, 25 or 30 fps while keeping the audio at normal speed. If scaling is unavailable the player uploads the original frame. A decoder failure restarts the video at the current position on the CPU. The device rule grants the player access to the A5 decoder, its media controller and the scaler. It leaves both camera nodes alone.

The single file in the dedicated Linux account is `/home/opaline/library-v1.json`. Neither browser profiles nor Codex credentials are read. Anonymous requests use YouTube and its image and media hosts. Input text and links travel to YouTube only for a search or playback. Topics use preset public searches. Media URLs and visitor context stay in memory. The process drops root before initializing SDL or making requests.

The feed clips input at the visible edge of the list. The mini-player sits above moving rows. In ordinary browsing the title and toolbar use two short texture updates. OpenGL ES blends the premultiplied Cairo surface directly. The fallback converts affected pixels during a texture upload and reuses the same texture during scrolling.

## Rebuild

Use the prepared Vela Alpine ARM sysroot and Cortex-A9 runner. See the [FFmpeg build](ffmpeg/README.md) for dependency and toolchain details. The output directory must be writable. The GitHub [ARM workflow](../scripts/ci-arm.sh) builds the sysroot and tests the program.

```sh
work="$PWD/devices/a5/build/opaline"
mkdir -p "$work" devices/a5/build/mini/arm
opaline/ffmpeg/build.sh arm "$work"
opaline/build.sh arm "$work" "$PWD/devices/a5/build/mini/arm/vela-opaline"
opaline/build.sh arm "$work" "$work/test-ui" test-ui.c
opaline/build.sh arm "$work" "$work/test-client" test-client.c
"$ARM_RUN" "$work/test-client"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$ARM_RUN" "$work/test-ui"
opaline/test-decoder.sh "$work" arm
```

Replace `arm` with `host` to link against the build machine’s SDL2, libcurl, libjpeg-turbo, GLib, PangoCairo, json-c and OpenSSL. The default tests run offline after building. For an optional live test, pass a public video ID to test-client, followed by desired resolution, seek time in seconds and duration. Use SDL_AUDIODRIVER=dummy for silent testing. The client prints counts and timings without dumping response bodies or temporary stream URLs.

For the ARM hardware option, include GStreamer 1.24 or later headers from Alpine's `gstreamer-dev` and `gst-plugins-base-dev`. Set `OP_VXD=yes` to require the headers, or `OP_VXD=no` for a software-only build. The player resolves the GStreamer libraries only on a device with decoder access.

For an offline host test, install the GStreamer development packages, libav, the video parsers and the base plugins. Run `opaline/test-vxd.sh "$work"` after the host FFmpeg build and `opaline/test-decoder.sh "$work" host`. This test substitutes a software element for the chip, checks NV12 presentation, then deliberately fails the element during playback to test the switch back to FFmpeg. Real hardware requires a separate device test.

For a separate check of the OpenGL ES blend path, build the host UI test and run it with an SDL2 offscreen driver and Mesa ES 2 support.

```sh
OP_TEST_GPU=1 LIBGL_ALWAYS_SOFTWARE=1 SDL_RENDER_DRIVER=opengles2 \
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy "$work/test-ui"
```

The test reads synthetic frames before presentation. It checks the fade on both backgrounds, movement beneath a mini-player, ignored touches below the visible list, and eight cached scroll updates without a row repaint. It uses no account or network access.
