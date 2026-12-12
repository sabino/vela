# Vela

An ARMv7 touch desktop for the P105 first-generation iPad mini running Cascadia Alpine with labwc. This package preserves the compositor, shell utilities, boot choice and existing background services. It adds a bottom-layer client, a resident lock screen, a short Home action, a top bar and a dedicated Codex launcher. It contains no Apple applications.

## Status

Physical installation is pending. All screenshots were captured from ARM programs under QEMU. The desktop ran with the Alpine labwc and Waybar binaries, synthetic battery and Wi-Fi data, a sample name and sample note. The two lock styles used the real renderer in its preview mode. The 512 MiB VM uses an ARM Debian test kernel and a minimal musl user space. It does not emulate the Apple panel, digitizer, PMU or kernel drivers. Its timings are not tablet timings.

## Install and recover

The package is cascadia-mini-armv7.tar.gz. Only use it on this target. Verify the outer archive against SHA256SUMS from the original delivery. The internal manifest detects corruption and is not a signature. Stage on persistent storage with room for the 33 MiB archive, roughly 101 MiB extracted, installed files and backups. Existing charging artwork and power helpers are reused when present.

From a trusted host with an already verified SSH key, run the following. Replace HOST and the archive path as needed. CASCADIA_KEY defaults to ~/.ssh/cascadia. The helper checks the P105 compatible string and architecture. It never searches the network, reboots the tablet or schedules a deferred installation.

```sh
./deploy.sh --check HOST /path/to/cascadia-mini-armv7.tar.gz
./deploy.sh --install HOST /path/to/cascadia-mini-armv7.tar.gz
```

Alternatively, extract into an empty directory on the iPad and use a root shell there.

```sh
sh install --check
sh install
/usr/local/bin/mini-check
```

The preflight runs a headless Calculator render, checks file hashes and starts the isolated CLI version command. The installer prints an exact recovery path. Save it. The last command runs once as codexmini in a private disposable test directory. It checks read-only and workspace-write rules, including a denial outside the workspace. Resolve any kernel check failure before running assistant tasks. Never disable the sandbox to get past it.

No running desktop, network or input process is restarted by the installer. The full change takes effect at the next normal labwc session. To bring up the Home layer early, run /usr/local/bin/mini-start & from the existing graphical terminal. This alone leaves the current Waybar and button service in memory. The normal startup helper switches button binaries while the panel is lit. Never run a second copy of p105-keys manually.

To restore files, run the exact printed command, for example sh /root/mini-before.XXXXXX/restore with the actual generated suffix. Restore removes newly installed files and puts the previous files back. It deliberately retains account data, the codexmini user, notes and preferences. Sign out of Codex first when retiring a device. Apply restored startup files on the next normal session. Restore the most recent installation first.

## Operations

* Home uses the existing labwc work area and the Wayland foreign-toplevel protocol. One short Home release asks it to minimize external windows. Long Home retains rotation lock and three presses retain the original task list. The top bar and the bottom gesture offer alternatives. The lock is a gesture guard with no passcode.
* Settings includes Lock Screen, Display, Battery, Wi-Fi, Bluetooth, Codex, Desktop and About. A confirmed Desktop selection changes the next boot only. Keep labwc selected to use Mini. The optional existing Catacomb desktop has its own behavior.
* Search opens fuzzel. Files and Terminal use PCManFM and foot. Wi-Fi, Bluetooth and rotation use the existing helpers. The touch editors in Notes and Settings work independently of wvkbd. Tab moves between controls, Enter activates and Escape cancels an edit or returns Home.
* The client accepts cascadia-mini home, settings, controls, library, calculator, notes, clock, calendar, store and codex. Its private datagram socket lives under XDG_RUNTIME_DIR. Home repaints on input and at the minute boundary. Stopwatch and Focus update once a second while visible. Lock and unlock are detected through /run/cascadia-screen-locked. When dark, the resident lock client waits for a wake notification. The charging sweep uses partial damage at an 80 ms interval while visible.
* State lives in /etc/cascadia. The timer files are lock-timeout-seconds and lock-screen-timeout-seconds. The defaults are 30 and 10. The files double-tap-wake, dim-wallpaper and reduce-motion store switches. The lock-design values 0, 1 and 2 select Automatic, Glass and Battery. The display name is lock-screen-name. The five UTF-8 notes are mini-note-0 through mini-note-4. Treat all as local plaintext.
* The offline store copies three native packages from /usr/local/share/cascadia-mini into the private mini-apps directory. It never fetches or runs third-party packages. Sketch is temporary. Clock and Focus have no alarm. The Calendar is a date viewer.
* Use the Codex button or mini-codex status, login, new, resume, files or logout. The launcher uses a clean environment and an unprivileged account with /home/mini/Projects and /home/mini/.codex. The terminal runs locally. Online inference requires network access and independent device sign-in. A file indicator does not prove a live sign-in. Use Check sign-in. Treat prompts, files and tool results as potentially shared. Grant approvals deliberately. Exit a session to reclaim memory.
* For a problem, inspect /tmp/cascadia-mini.log, /tmp/waybar.log, /tmp/cascadia-idle-lock.log and /tmp/cascadia-osd-keys.log. A previous Settings program is preserved as /usr/local/libexec/cascadia-settings-legacy when available.

## Build and verify

Run commands from devices/a5/tools/desktop/mini. The sources use Wayland protocols, Cairo, Pango, Fontconfig, GLib and xkbcommon. The wallpaper is generated from silk.c. The Inter font and license are supplied under devices/a5/build/mini/assets in the source archive. The old charging generator needs Python, PyGObject, GTK 3 bindings and pycairo on the build host only. The running shell uses native C.

```sh
./build-assets.sh
./build.sh
./check.sh
export ARM_SYSROOT=/path/to/armv7-alpine-sysroot
export CASCADIA_ROOT=/srv/cascadia-root
export CROSS="$PWD/arm-cc" ARM_RUN="$PWD/arm-run"
B=$(realpath ../../../build/mini)
./build.sh "$B/arm"
cp "$B"/arm/*.pkg "$B/arm/share/"
./arm-test.sh
```

The cross wrapper needs Clang, lld, an Alpine hard-float sysroot with libc headers, startup objects, libgcc.a and development headers, and the target shared libraries in CASCADIA_ROOT. Build ../../p105-keys.c with a 32-bit ARM Linux compiler using -Os -static -s and place it at $B/arm/p105-keys. A compatible ARM build is also in the binary package.

Codex uses the upstream 0.106.0 source tag and a narrow patch to seccompiler and the Linux sandbox. See port/armv7.patch. This is a custom build of an older release. For the Rust build, install toolchain 1.98.0 with armv7-unknown-linux-musleabihf, Clang, llvm-ar, llvm-strip, rust-lld, pkgconf, patch and QEMU user mode. Provide static OpenSSL, libcap, libatomic, liblzma, bzip2 and zlib archives with pkg-config data in the ARM sysroot. Use a fresh build directory and several GiB of scratch storage.

```sh
./port/build.sh /path/to/empty-build "$ARM_SYSROOT"
python3 port/smoke.py "$B/arm/codex"
./bundle.sh
```

The final command prints a directory containing the installer, restore script, template, manifest and files. Package its contents as tar.gz. The build helper verifies the upstream tag archive and crate hashes before patching. The ARM source bundle does not contain upstream Rust dependencies, access tokens or an account.

The VM integration test uses a signed Alpine armv7 BusyBox static package and Debian armhf installer kernel with the hashes recorded in port/vm/SHA256SUMS. The kernel originally came from https://deb.debian.org/debian/dists/stable/main/installer-armhf/current/images/netboot/vmlinuz and may rotate. Build port/reply.c with the ARM compiler. Build port/vm/Dockerfile as cascadia-mini-armtest:local. From a scratch folder with those two test inputs at their listed paths, run port/vm/check.sh with absolute paths to the ARM Codex, the compiled reply program and the ARM musl loader. The VM has no NIC. Its hardcoded loopback replies exercise a real shell write and the tool response, without an account or external inference. See port/vm/verified.txt.

The guide generator takes a PDF output path and needs ReportLab, Noto Sans and the DejaVu Sans Mono font from the Alpine root. Captures are in devices/a5/build/mini/shots in the source archive.
