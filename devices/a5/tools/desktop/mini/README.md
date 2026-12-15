# Vela

An ARMv7 touch desktop for the P105 first-generation iPad mini running Cascadia Alpine with labwc. This package preserves the compositor, shell utilities, boot choice and existing background services. It adds a bottom-layer client, a resident lock screen, a short Home action, a top bar and a dedicated Codex launcher. It contains no Apple applications.

## Status

See the P105 [hardware record](../../../../../VERIFICATION.md#vela-170-on-the-p105). Release screenshots used ARM programs under QEMU. The desktop ran with the Alpine labwc and Waybar binaries, synthetic battery and Wi-Fi data, a sample name and sample note. The two lock styles used the real renderer in its preview mode. The 512 MiB VM uses an ARM Debian test kernel and a minimal musl user space. It does not emulate the Apple panel, digitizer, PMU or kernel drivers. Its timings are not tablet timings.

## Install and recover

Use the [Vela installer](https://sabino.pro/vela/install.html) or verify vela-armv7.tar.gz against the release SHA256SUMS. Extract a trusted archive into a new root-only directory on the P105 and run the following.

```sh
sh install --check
sh install
/usr/local/bin/mini-check
```

The preflight runs a headless Calculator render, checks file hashes and starts the isolated CLI version command. The installer prints an exact recovery path. Save it. The last command runs once as codexmini in a private disposable test directory. It checks read-only and workspace-write rules, including a denial outside the workspace. The same check is in Codex → Account → Setup. Resolve kernel check failures before relying on workspace shell commands. The separate touch app builder works independently. Never disable the sandbox to get past it.

No running desktop, network or input process is restarted by the installer. The full change takes effect at the next normal labwc session. To bring up the Home layer early, run /usr/local/bin/mini-start & from the existing graphical terminal. This alone leaves the current Waybar and button service in memory. The normal startup helper switches button binaries while the panel is lit. Never run a second copy of p105-keys manually.

To restore files, run the exact printed command, for example sh /root/mini-before.XXXXXX/restore with the actual generated suffix. Restore removes newly installed files and puts the previous files back. It deliberately retains account data, the codexmini user, notes and preferences. Sign out of Codex first when retiring a device. Apply restored startup files on the next normal session. Restore the most recent installation first.

## Multi-touch and Web Lite in 1.7

Pinch applies to the sensor crop and saved media. In the Photos viewer, zoom is relative to the fitted image and panning is constrained to its rotated bounds. Ten drawing streams share one surface. Home folders store validated app identities and an optional label in the existing layout. Quick drops swap icons and the grouping highlight appears after 235 ms.

Build [Web Lite](../../../../../lite/) into the ARM output before publishing a release. The desktop can also be built without the browser for development.

For a bounded compositor timing sample run `cascadia-mini --frames-start` on the current Vela seat. Perform a gesture and run `cascadia-mini --frames-stop` within 30 seconds. The reply contains up to 512 Wayland frame callbacks in elapsed microseconds. D and C identify switcher drag and coast. H and P identify Home swipe and animation. T covers view transitions, F covers Freeform and M covers Settings. The sample is in RAM and is discarded on lock. These callbacks report the compositor's readiness for another frame. Actual scanout can differ.

## Home and settings in 1.4

The new preview uses a native 40 px status strip on the existing upper edge surface. Vela reserves the status area over Linux windows and hides it for edge-to-edge media. Single Home returns to Home. Double Home or a slow bottom swipe opens the switcher. Swipe in from the left edge to switch back. Control Center is available from the top edge, and the battery opens the panel by touch. The left time opens Clock. Compact mode is in Settings → Status Bar. On an ordinary native page, the middle group opens Home, Search or Codex.

Home reads the two system application directories with /usr/local taking precedence. It respects Hidden, NoDisplay, OnlyShowIn, NotShowIn and executable availability. It excludes duplicate shell shortcuts. A separate table accepts up to 256 validated personal apps and additional Linux entries, 512 combined. Home uses gtk-launch for ordinary Linux apps and vela-open for validated projects. Vela launches the three supported SDL games directly on Wayland so it can pause only the game processes it owns. The two SuperTux entries share a launch guard. A paused game still occupies RAM. Close it before another large task. The layout does not carry commands. The desktop reads only a fixed-size image and title from personal packages. The project runner drops privileges to run the code.

The first five items are in the dock. Pages contain six groups of four positions, arranged in six columns in landscape and four in portrait. Each widget can fill a group or a single cell. Move a large widget over an occupied group to exchange the contents. Drag across pages by pausing at the edge. In edit mode tap a widget for size and removal options. The gallery supports one instance of each kind. Missing and duplicate names are ignored. A Vela 2 header distinguishes the new saved layout from a legacy list. An asynchronous writer serializes changes to /etc/cascadia/home-order. During writes the latest queued arrangement is used for reloading.

Settings has 25 sections. Use its search field or flick the sidebar. The menu is one cached strip. Highlight and thumb positions move independently of the text, with a separate stationary detail view. App tiles and live data use separate GPU textures. Page changes and edit controls normally reuse both. The software renderer also supports scrolling. On smaller installations, missing UI plates fall back to Cairo. Appearance changes apply on the next minute boundary or immediately after a manual change. Color and sizing follow Settings → Home Screen & Dock.

The touch browser announces keyboard focus with fixed field modes. Gecko only accepts these messages for the current HTTPS document under its web process. Vela treats password and marked credential fields as private. Keep the status bar keyboard button available for custom editors. A bottom swipe is measured in the surface that received contact, including the separate system keyboard.

## Navigation, load and video

A short Home release waits 340 ms for a second press. From the switcher, Home returns to the original view or window by identity. Closing that view first returns to Home. A fast flick from the lower edge goes Home, a slow pull opens the switcher, and the left edge alternates between applications. RAM-only RGB565 previews use a 320-pixel long edge for the latest six views and 144 for older cards, with 32 total slots. Locking invalidates all previews. Lists scroll by touch with clipped hit regions and momentum. Reduce Motion disables coasting.

Settings → Status Bar has four live indicators. CPU excludes I/O wait. Disk reflects busy time from the active device and shows Wait for a long in-flight request. Recently closed apps and paused games are excluded from the active count. With the screen locked, sampling stops.

The [Opaline executable](../../../../../opaline/) has its own unprivileged user, SDL window and FFmpeg build. Copy it into the ARM output before packaging. The desktop launches it by ID and handles the keyboard, app switcher and Home gestures. The complete public release uses `scripts/publish-bundle.sh` with squashfs-tools on the build machine. `--compact` mounts the Codex image from a single versioned path. Only the matching SHA-256 can be reused by `--upgrade`.

## Local media and notes

* Camera and Magnifier use 640 × 480 YUYV and the device’s V4L2 driver. Camera never starts from a Codex tool request. Lock, a covering app or opening an overlay stops the lens. The Camera app can rotate the picture, apply a digital zoom and delay the shutter. Photos reads local JPEG, PNG and Vela clips from /root/Pictures. Favorites and recently deleted items are local. Video uses 15 or 30 fps Motion JPEG with 24 kHz signed 16-bit mono PCM for up to 60 seconds or 28 MiB. Tap FPS before starting to choose the rate. Low Power Mode uses 15 fps. The higher setting can reach the size limit sooner. The microphone clock determines frame timing. A late camera repeats a frame while the audio continues. Denying microphone access prevents recording. Older silent clips still play.

The ISP opens and closes on a worker. A four-buffer V4L2 queue supplies the latest YUYV frame, with a read fallback and a full-range path for H4ISP. Cortex-A9 NEON handles conversion. The accelerated renderer keeps controls on a separate layer. Recording hands completed buffers to the encoder by exchanging ownership. Quarter-turns use a tiled pixel copy. The player signals new frames with eventfd. The recording timer reuses a small texture of digits. The compressed file stays in bounded anonymous memory until capture stops. A worker syncs a hidden file and renames it for Photos. Wait for the save confirmation before powering off.
* Music reads local tracks in /root/Music with libsndfile and aplay. Voice Memos writes up to 15 minutes of mono 16 kHz WAV to /root/Recordings. Opening another app or locking ends recording. Allow voice input in Privacy & Security. A network service is used only for Codex voice or transcription.
* Notes uses mini-note-0 through mini-note-31 plus note-state. Contacts, reminders and journal entries use item-* files, and daily calendar text uses event-YYYY-MM-DD. All are local plaintext. The bin for Notes is reversible and counts toward its 32 entries. Reminders provides a checklist. Alarms and timers require a running Vela session. They do not survive restarting the launcher.
* Weather uses a city search and an explicit refresh. The city name goes to the Open-Meteo geocoding API, and the selected coordinates go to its forecast API. The last reply is saved locally. Forget city clears it. See the [provider terms](https://open-meteo.com/en/terms) and [location attribution](https://open-meteo.com/en/docs/geocoding-api). Maps uses the OpenStreetMap website. No location listener runs in the background.

## Codex

Public installations use workspace-write by default. Direct shell access in Settings → Codex is optional. It sets danger-full-access for the project account on new and resumed requests. Turning it off restores workspace-write for the next request. Reopen existing Terminal windows after changing modes. Direct commands can access that account’s sign-in files and network. The root tool still requires exact command review. The offline direct check invokes command/exec against an empty temporary Codex home.

Character preview in Settings → Keyboard enlarges the held character and follows downward flicks. Vela suppresses the preview in its password editor. Disable the feature for sensitive input in external windows.

The picker requests visible models through model/list. Model and effort choices are validated against the server and saved in codex-model. Choosing Use thread setting leaves the conversation’s own overrides in effect. The picker is for text, distinct from experimental live voice. If an account changes, refresh the list. To limit memory, Vela displays recent messages, keeps up to 16 exchanges in memory and presents history five sessions at a time. The server stores the longer history. A failed resume leaves the active conversation unchanged. Work continues in the background subject to the existing limits on voice, project tools and approval. Text rendering is coalesced while replies stream.

## Operations

* Home uses the existing labwc work area and the Wayland foreign-toplevel protocol. A short Home press minimizes external windows and shows Home. Long Home retains rotation lock and three presses retain the original task list. The top bar and the bottom gesture offer alternatives. The lock is a gesture guard with no passcode.
* Settings includes Lock Screen, Display, Battery, Wi-Fi, Bluetooth, Codex, Desktop and About. A confirmed Desktop selection changes the next boot only. Keep labwc selected to use Vela. The optional existing Catacomb desktop has its own behavior.
* Pull down on Home for local Search. Pull from the very top for Control Center. Tap a radio to expand it, then choose a row for details. Tap outside a panel or swipe up to close. Top bar buttons offer tap alternatives. Files has a native browser with an option to launch PCManFM. Terminal opens foot. In a Linux window the keyboard icon opens a virtual Wayland keyboard. The legacy launcher and keyboard are fallbacks.
* The client accepts cascadia-mini opaline, home, search, keyboard, wifi, bluetooth, settings, controls, library, calculator, notes, clock, calendar, store, tasks, switcher and codex. Its private datagram socket lives under XDG_RUNTIME_DIR. Home repaints on input and at the minute boundary. Stopwatch and Focus update once a second while visible. Lock and unlock are detected through /run/cascadia-screen-locked. When dark, the resident lock client waits for a wake notification. The charging sweep uses partial damage at an 80 ms interval while visible.
* State lives in /etc/cascadia. The timer files are lock-timeout-seconds and lock-screen-timeout-seconds. The defaults are 30 and 10. The files double-tap-wake, dim-wallpaper and reduce-motion store switches. The lock-design values 0, 1 and 2 select Automatic, Glass and Battery. The display name is lock-screen-name. Earlier builds used the first five UTF-8 note files. Treat all as local plaintext.
* The store checks six pinned modules. Utilities install locally. Games can download over HTTPS and have a bundled fallback in /usr/local/share/cascadia-mini. Sketch is temporary. Focus is a quiet countdown. Clock includes a session alarm and a timer. Calendar can save text for each day.
* Use the Codex button or mini-codex status, login, new, resume, files or logout. The launcher uses a clean environment and an unprivileged account with /home/mini/Projects and /home/mini/.codex. The terminal runs locally. Online inference requires network access and independent device sign-in. A file indicator does not prove a live sign-in. Use Check sign-in. Treat prompts, files and tool results as potentially shared. Grant approvals deliberately. Exit a session to reclaim memory.
* For a problem, inspect /tmp/cascadia-mini.log, /tmp/cascadia-idle-lock.log and /tmp/cascadia-osd-keys.log. A previous Settings program is preserved as /usr/local/libexec/cascadia-settings-legacy when available.

## Touch controls in the current source

* The top edge uses a 40-pixel surface on native views and two narrow input strips for the bottom and left gestures over Linux windows. A short, quick drag needs 40 pixels of travel. Slower pulls need 84. Shorter gestures snap back. The overlay moves Wayland subsurfaces at compositor frame callbacks. Home supplies a softened background. Over external apps the background is translucent and Vela never reads the window contents.
* Search builds an in-memory list on open. It includes Settings, built-in and installed apps, validated local projects, up to 26 characters of each note’s first line and visible application entries under /usr/share/applications. Results are ranked locally. Type an expression such as 24 * 8, then press Search to open the result in Calculator. Closing the panel clears the list and query.
* Wi-Fi has All and Known filters. Bluetooth has All and Paired. The pages show the current connection, boot preference, discovery and individual details. Power controls share one worker with Control Center. Wi-Fi uses the existing join and disconnect helpers plus the interface and its own rfkill switch. Bluetooth uses the BlueZ Powered property. Discovery runs on demand in a worker. Rows open during a scan. A result keeps its identity by network name or Bluetooth address if the list reorders on completion. Wi-Fi passwords go through standard input. They are excluded from undo and cleared on cancel or lock.
* Settings → Display writes appearance (0 light, 1 dark, 2 automatic) and keyboard-theme (0 match, 1 light, 2 dark). The defaults are Light and Match iPad respectively. Automatic uses dark mode from 19:00 to 07:00 local time by default. Settings → Date & Time edits the schedule. The globe saves keyboard-pt. External apps and games can have their own colors. Paste uses wl-paste for native editors. On external windows the toolbar sends keyboard shortcuts.
* A native host build runs ui-art.c to generate optional ui1-*.argbz files for both orientations. The bundle installs these in /usr/local/share/cascadia-mini. Only fixed artwork is precomputed. Labels, hit targets, query results, connection state and feedback remain live. Missing files fall back to Cairo. Set TOUCH_PREVIEW to an existing directory when running check.sh to save sample-data screenshots. On the device, touch-test --device-radios checks discovery and prints counts without joining or pairing.

## Motion in the current source

Motion runs in the native client. It adds no polling service. The launcher uses the Wayland frame callback only during motion. On the tested tablet it loads EGL and GLES at runtime, draws a cached wallpaper and batches icons, labels and live widgets into two texture sheets. It uses one ordinary app texture and a second during panel changes. Resizing, locking or covering the desktop cancels gestures and releases the window and textures. An EGL failure switches to the two-buffer Cairo path. Launch with VELA_SOFTWARE=1 to force that path. The SGX path uses the Mesa linear texture option for the launcher's own clamped single-level surfaces. Vela respects an explicit SGX_LINEAR_TEX value, including 0 for a comparison. It removes its automatic override before launching another graphical app. The lock slider uses small damage rectangles. An interrupted slide glides back over 175 ms.

* Tap a page dot or swipe horizontally. Arrow keys change pages. At the default hold speed, hold an app for 430 ms. Drop quickly to swap or dwell in the middle of the target until the folder highlight appears. The same gesture works between the dock and the grid. Pause for 370 ms inside the outer 32 pixels to carry an icon between pages. Release away from a destination to cancel. Tap Done, empty space or Home to leave editing. Home again from the second page returns to the first.
* The home-order file records stable IDs, positions and sizes, starting with the dock. A completed swap schedules an atomic save. The launcher ignores duplicates and unavailable names. Unfamiliar files cannot specify executables.
* Settings → Display → Preview motion or `cascadia-mini motion` runs a short tour while Vela is unlocked and visible. The tour visits Calendar and returns Home. It sends no synthetic seat input and writes no layout. A tap stops it. Launch the shell with MINI_MOTION_STATS=1 to print timings during the tour only. Reduce motion keeps paging and rearrangement available without easing, wiggle or the charging sweep.
* Vela animates its own views. Independent Linux windows remain under labwc control. Their icons lift briefly when tapped. The launcher pauses when covered.

## Build and verify

Run commands from devices/a5/tools/desktop/mini. The sources use Wayland scanner and protocols, Cairo, Pango, Fontconfig, GLib and GIO, xkbcommon, libcurl and json-c. Install libjpeg-turbo development headers for both architectures, with libjpeg and libsndfile on the tablet. For an older cross sysroot you can set VELA_JPEG_INCLUDE to the target directory containing jpeglib.h. The fallback builds without these headers have limited media support. The original wallpaper is generated from silk.c. The Inter font and license are supplied under assets at the top level of the checkout. The old charging generator needs Python, PyGObject, GTK 3 bindings and pycairo on the build host only. The running shell uses native C.

```sh
./build-assets.sh
./build.sh
cp ../../../build/mini/host/*.pkg ../../../build/mini/assets/
./check.sh
export ARM_SYSROOT=/path/to/armv7-alpine-sysroot
export CASCADIA_ROOT=/srv/cascadia-root
export CROSS="$PWD/arm-cc" ARM_RUN="$PWD/arm-run"
B=$(realpath ../../../build/mini)
./build.sh "$B/arm"
cp "$B"/arm/*.pkg "$B/arm/share/"
cp "$B"/host/wall-*.jpg "$B"/host/ui1-*.argbz "$B/arm/"
./arm-test.sh
```

For the GPU path the build sysroot also needs EGL/egl.h, GLES2/gl2.h and wayland-egl.h. Builds without those headers keep software rendering. The cross wrapper needs Clang, lld, an Alpine hard-float sysroot with libc headers, startup objects, libgcc.a and development headers, and the target shared libraries in CASCADIA_ROOT. Build ../../p105-keys.c with a 32-bit ARM Linux compiler using -Os -static -s and place it at $B/arm/p105-keys. A compatible ARM build is also in the binary package.

Codex uses upstream 0.177.4 with the ARM changes in port/armv7.patch. See port/PORT-NOTICE for scope. The CLI sandbox requires bubblewrap, namespaces and seccomp. For the Rust build, install toolchain 1.98.0 with armv7-unknown-linux-musleabihf, Clang, llvm-ar, llvm-strip, rust-lld, pkgconf, patch and QEMU user mode. The offline smoke test uses host bubblewrap to mount the admin skills in isolation. Provide static OpenSSL, libcap, libatomic, liblzma, bzip2 and zlib archives with pkg-config data in the ARM sysroot. Use a fresh disk-backed build directory with at least 8 GiB available. The build defaults to one Cargo job and one Rayon worker. On a shared computer, run it in a separate resource-limited service. Keep the compiler cache on disk so a cancelled build can reuse completed dependencies.

```sh
./port/build.sh /path/to/empty-build "$ARM_SYSROOT"
python3 port/smoke.py "$B/arm/codex"
(cd ../../../../.. && docker build --platform linux/arm/v7 -t vela-arm-test:local -f scripts/Dockerfile . && scripts/companion-build.sh)
./bundle.sh
```

The final command prints a directory containing the installer, restore script, template, manifest and files. Package its contents as tar.gz. The build helper verifies the upstream tag archive and crate hashes before patching. The ARM source bundle does not contain upstream Rust dependencies, access tokens or an account.

The VM integration test uses a signed Alpine armv7 BusyBox static package and Debian armhf installer kernel with the hashes recorded in port/vm/SHA256SUMS. The kernel originally came from https://deb.debian.org/debian/dists/stable/main/installer-armhf/current/images/netboot/vmlinuz and may rotate. Build port/reply.c with the ARM compiler. Build port/vm/Dockerfile as vela-virt:local. From a scratch folder with those two test inputs at their listed paths, run port/vm/check.sh with absolute paths to the ARM Codex, the compiled reply program and the ARM musl loader. The VM has no NIC. Its hardcoded loopback replies exercise a real shell write and the tool response, without an account or external inference. See port/vm/verified.txt.

The older guide.py built the Cascadia prototype guide. The Vela manual uses scripts/guide.cjs and the screenshots under docs/images.


## Distribution

Build the Lua runner with scripts/touch-build.sh using the same ARM Alpine image as scripts/companion-build.sh. Use scripts/publish-bundle.sh from the repository root after building the ARM shell, button daemon, Codex, assets and browser companions. It verifies all six module copies and creates the release archive and pinned installer scripts. Regenerate Pages with python3 scripts/site.py. Use node scripts/guide.cjs with playwright-core and Chromium on a development workstation for the PDF. See the [test record](../../../../../VERIFICATION.md).

The platform helpers are overlaid by the installer. On standard P105 systems a per-window labwc rule removes the redundant system title bar from Vela Browser. The installer retains a copy of changed configuration files for recovery. The browser runs as velaweb. App Store can install LibreWolf using the package pins under integration/browser. The touch interface uses the package’s Gecko runtime with one remote page. Its menu can switch to a separate desktop profile for downloads and extensions. Project previews use the separate WebKitGTK view. The companion build requires Docker with ARMv7 binfmt on non-ARM hosts. The app server uses the unprivileged mini-session wrapper. Physical voice input requires the separate microphone driver.

## Live voice on a P105

A signed-in WebRTC session opens the microphone only after the server and media helper are ready. The foreground relay polls the capture, playback and peer pipes independently of Wayland. Its input queue holds up to eight 20 ms frames and the output queue twelve. Those are user-space bounds. Kernel and sound device buffers are separate. A transient stall discards old frames first. Sustained failure or a closed endpoint ends the session. The UI suspends the worker before closing the microphone on mute and ends it on Home, backgrounding or lock. The preinstalled SpeexDSP library filters acoustic echo if present. Other installations retain speaker ducking.

The host and ARM tests simulate unrelated helper exits, blocked transport in both directions, lock, mute, a partial first audio sample, loss of the remote endpoint and a known acoustic delay. They do not contact a live account.
