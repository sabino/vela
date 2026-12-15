# Web Lite

Web Lite is a GTK 3 reading browser built from NetSurf 3.11 for Vela on ARMv7 Linux. It has its own Home and App Store entry. Browser still runs LibreWolf and keeps its existing profile.

Tap the address field to search with DuckDuckGo or enter a website. A bare hostname opens over HTTPS. Tap a link to follow it, hold it to open the context menu, drag to scroll and spread two fingers to zoom. Text reflows after the gesture. Use the plus button for a new tab. NetSurf's menu includes bookmarks, history and page tools. Use Browser for JavaScript, streaming video and complex web applications. Web Lite builds without a JavaScript engine. Image support depends on the installed libraries. WebP is optional.

## Resource use

The app opens one Wayland connection as the desktop owner, drops to the existing unprivileged browser account, then starts GTK. No separate Web Lite service runs. Site history, settings and bookmarks use NetSurf's configuration directory. Its HTTP disk cache defaults to zero. Downloads go to the browser account's home. Start-page links do not load remote thumbnails.

The visible tab can retain five immutable half-screen buffers. The compositor moves and crops them during scrolling and pinch. They expire after 5.2 seconds at rest. Pages can still use substantially more memory for text, stylesheets, decoded images and additional tabs. Close unused tabs on a 512 MiB device. The GTK fallback works without Wayland viewporter support.

## Build from source

Run this on a Linux build machine with a C compiler, GNU make, pkg-config, Python 3, Perl, gperf, wayland-scanner, GLib build tools and GTK 3 with the Wayland backend. Install development headers for Cairo, Fontconfig, GTK, libcurl, OpenSSL, Expat, libwebp, libpng, libjpeg, zlib and Wayland, plus wayland-protocols. The build uses a single worker.

```sh
lite/build.sh devices/a5/build/mini/arm
```

The optional second argument is a local `netsurf-all-3.11.tar.gz` archive. The script verifies the SHA-512 from Alpine's 3.24 packaging, applies the Vela changes in a fresh directory and builds the browser and its libraries. A native build targets the build machine. For a cross build put the target compiler named `$HOST-gcc` on PATH, set `HOST`, `LITE_CC`, `AR`, `RANLIB`, `STRIP` and configure pkg-config for the target libraries. Keep the native compiler available as `cc` for build tools. The release uses ARMv7 hard float, Cortex-A9, NEON and position-independent code. Set `SOURCE_DATE_EPOCH` to a UTC timestamp in seconds to fix the build date. The release date for 1.7.0 is 15 December 2026. The HTML entity generator uses a fixed order during compilation. Do not ship an x86 build to the iPad.

For the Clang cross build, `scripts/ci-arm.sh` sets up an Alpine development tree. After that setup, use the same `ARM_SYSROOT` and run the following command with Clang, LLD and LLVM tools on the host.

```sh
lite/arm-build.sh devices/a5/build/mini/arm
```

The Vela bundle includes the ARM executable and its companion resources when both are present. The installed executable is `/usr/local/bin/vela-lite` and its static resources are under `/usr/local/share/vela/lite/`. A source build running outside Vela needs the resources at this path for the start page.

## Sources and licence

Vela's integration is licensed under GPL-2.0-or-later. The upstream release, including its libraries, is available from [NetSurf](https://www.netsurf-browser.org/downloads/source/) and with the Vela release. The Vela changes are in this directory. The build generates the component notices from those sources. No browser history or personal data is included.

When running a test build as an unprivileged desktop user, `VELA_LITE_MEASURE=1` enables interval counts in microseconds on standard error. `VELA_LITE_SOFTWARE=1` disables the strip cache for comparison. These switches are cleared on a normal launch from Vela.
