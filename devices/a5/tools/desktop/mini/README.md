# Vela

An ARMv7 touch desktop for the P105 first-generation iPad mini running Cascadia Alpine with labwc. This package preserves the compositor, shell utilities, boot choice and existing background services. It adds a bottom-layer client, a resident lock screen, a short Home action, a top bar and a dedicated Codex launcher. It contains no Apple applications.

## Status

The v1.1.0 package and a later motion build ran on a physical P105. See the [hardware record](../../../../../VERIFICATION.md#physical-ipad-mini). Release screenshots used ARM programs under QEMU. The desktop ran with the Alpine labwc and Waybar binaries, synthetic battery and Wi-Fi data, a sample name and sample note. The two lock styles used the real renderer in its preview mode. The 512 MiB VM uses an ARM Debian test kernel and a minimal musl user space. It does not emulate the Apple panel, digitizer, PMU or kernel drivers. Its timings are not tablet timings.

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

## Operations

* Home uses the existing labwc work area and the Wayland foreign-toplevel protocol. One short Home release asks it to minimize external windows. Long Home retains rotation lock and three presses retain the original task list. The top bar and the bottom gesture offer alternatives. The lock is a gesture guard with no passcode.
* Settings includes Lock Screen, Display, Battery, Wi-Fi, Bluetooth, Codex, Desktop and About. A confirmed Desktop selection changes the next boot only. Keep labwc selected to use Vela. The optional existing Catacomb desktop has its own behavior.
* Search opens fuzzel. Files and Terminal use PCManFM and foot. Wi-Fi, Bluetooth and rotation use the existing helpers. The touch editors in Notes and Settings work independently of wvkbd. Tab moves between controls, Enter activates and Escape cancels an edit or returns Home.
* The client accepts cascadia-mini home, settings, controls, library, calculator, notes, clock, calendar, store and codex. Its private datagram socket lives under XDG_RUNTIME_DIR. Home repaints on input and at the minute boundary. Stopwatch and Focus update once a second while visible. Lock and unlock are detected through /run/cascadia-screen-locked. When dark, the resident lock client waits for a wake notification. The charging sweep uses partial damage at an 80 ms interval while visible.
* State lives in /etc/cascadia. The timer files are lock-timeout-seconds and lock-screen-timeout-seconds. The defaults are 30 and 10. The files double-tap-wake, dim-wallpaper and reduce-motion store switches. The lock-design values 0, 1 and 2 select Automatic, Glass and Battery. The display name is lock-screen-name. The five UTF-8 notes are mini-note-0 through mini-note-4. Treat all as local plaintext.
* The store checks six pinned modules. Utilities install locally. Games can download over HTTPS and have a bundled fallback in /usr/local/share/cascadia-mini. Sketch is temporary. Clock and Focus have no alarm. The Calendar is a date viewer.
* Use the Codex button or mini-codex status, login, new, resume, files or logout. The launcher uses a clean environment and an unprivileged account with /home/mini/Projects and /home/mini/.codex. The terminal runs locally. Online inference requires network access and independent device sign-in. A file indicator does not prove a live sign-in. Use Check sign-in. Treat prompts, files and tool results as potentially shared. Grant approvals deliberately. Exit a session to reclaim memory.
* For a problem, inspect /tmp/cascadia-mini.log, /tmp/waybar.log, /tmp/cascadia-idle-lock.log and /tmp/cascadia-osd-keys.log. A previous Settings program is preserved as /usr/local/libexec/cascadia-settings-legacy when available.

## Motion in the current source

The released v1.1.0 archive predates the motion changes. The preview runs in the existing native client. It adds no polling service. The launcher uses the Wayland frame callback only during motion. On the tested tablet it loads EGL and GLES at runtime, draws the widgets into a cached background and batches the icons and labels into one texture. It uses one ordinary app texture and a second during panel changes. Resizing, locking or covering the desktop cancels gestures and releases the window and textures. An EGL failure switches to the two-buffer Cairo path. Launch with VELA_SOFTWARE=1 to force that path. The lock slider uses small damage rectangles. An interrupted slide glides back over 175 ms.

* Tap either page dot or swipe horizontally. Arrow keys change pages. Hold an app icon for 430 ms, then drag it over another icon to swap. The same gesture works between the dock and the grid. Pause for 370 ms inside the outer 32 pixels to carry an icon between pages. Release away from a destination to cancel. Tap Done, empty space or Home to leave editing. Home again from the second page returns to the first.
* The home-order file stores the dock first, then both pages. It contains one app name per line. A completed swap writes it atomically. The launcher ignores duplicates and unavailable names. Unfamiliar files cannot specify executables.
* Settings → Display → Preview motion or `cascadia-mini motion` runs a short tour while Vela is unlocked and visible. The tour visits Calendar and returns Home. It sends no synthetic seat input and writes no layout. A tap stops it. Launch the shell with MINI_MOTION_STATS=1 to print timings during the tour only. Reduce motion keeps paging and rearrangement available without easing, wiggle or the charging sweep.
* Vela animates its own views. Independent Linux windows remain under labwc control. Their icons lift briefly when tapped. The launcher pauses when covered.

## Build and verify

Run commands from devices/a5/tools/desktop/mini. The sources use Wayland scanner and protocols, Cairo, Pango, Fontconfig, GLib, xkbcommon, libcurl and json-c. The wallpaper is generated from silk.c. The Inter font and license are supplied under assets at the top level of the checkout. The old charging generator needs Python, PyGObject, GTK 3 bindings and pycairo on the build host only. The running shell uses native C.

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

The platform helpers are overlaid by the installer. The browser launches as velaweb and requires WebKitGTK 4.1 from the user's Alpine repositories. The companion build requires Docker with ARMv7 binfmt on non-ARM hosts. The app server uses the unprivileged mini-session wrapper. Physical voice input requires the separate microphone driver.
