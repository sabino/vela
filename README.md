# Vela

A native touch desktop and app platform for the first Wi-Fi iPad mini running Cascadia Linux. Vela keeps labwc and adds a Wayland home screen, a resident gesture lock, Settings, a small app store and a Codex workspace. This independent project builds on [Project Cascadia](https://github.com/rzxvx/Project-Cascadia).

[Install](https://sabino.pro/vela/install.html) · [App Store](https://sabino.pro/vela/store.html) · [Illustrated guide](https://sabino.pro/vela/guide.html) · [PDF](https://sabino.pro/vela/Vela-Guide.pdf) · [SDK](https://sabino.pro/vela/sdk.html) · [Release](https://github.com/sabino/vela/releases/tag/v1.3.1-r1)

![Landscape Home, ARM test capture](docs/images/home.png)

## Hardware preview

The target is P105, Alpine ARMv7 hard-float and a working Cascadia labwc session. Existing iOS installations, partitioning, boot firmware and kernel deployment are outside the installer. Vela 1.1.0 and the subsequent motion and touch builds ran on a physical P105. See the [test record](VERIFICATION.md#physical-ipad-mini). Treat the slide lock as a gesture guard. It has no passcode.

## Vela 1.3.1

Download the [ARMv7 release](https://github.com/sabino/vela/releases/tag/v1.3.1-r1) or [build from source](devices/a5/tools/desktop/mini/README.md). The compact upgrade reuses a matching Codex executable.

* **Home and the status bar.** Swipe across pages, drag and swap icons, or tap the clock and battery. The first five positions belong to the dock. App Library and Search share the same catalog as Home. It includes trusted Linux desktop entries, installed store modules and validated personal apps. When both SuperTux launchers are available, Home uses touch controls. The separate keyboard version remains in App Library.
* **Widgets.** Hold an icon or empty space and tap Add Widget. Clock, Batteries, Codex, Calendar, Notes, Storage, Wi-Fi and Weather use the same gesture system. Move, resize or remove a widget in edit mode. Layout changes go through an ordered save queue.
* **Settings.** Swipe the sidebar or use its search field. Choose an appearance schedule, wallpaper, app icon style, text weight, keyboard settings, gestures and media permissions. Vertical speaker and brightness controls are in Control Center.
* **Apps.** Camera uses the two P105 V4L2 devices. Shots use the preview dimensions. Tap the FPS control in Video to choose 15 fps for smaller files or 30 fps for smoother motion. Both modes pair Motion JPEG with 24 kHz mono PCM in AVI files. Allow Microphone before recording. Each clip is limited to 60 seconds or 28 MiB. Photos can play both new and older silent clips. Camera settings include a boost for quiet recordings and Auto FPS for dim light. Freeform updates only the changed part of a stroke on the GPU and saves nearby edits together. Photos has favorites and a recoverable bin. Notes supports checklists, pinning and 32 local entries. Files, Books, Music, Voice Memos, Journal, Contacts, Reminders, Freeform, Games, Shortcuts and Tips share the native shell. Maps opens OpenStreetMap in Vela Web. Weather sends a city query and selected coordinates to [Open-Meteo](https://open-meteo.com/) on request. Review the provider’s [noncommercial terms](https://open-meteo.com/en/terms) before distribution.
* **Codex.** Tap the title in chat to choose a model and one of its supported effort levels. The menu comes from the [local app server](https://developers.openai.com/codex/app-server/). Tap the two lines for recent chats, the pencil for a new one and + for project tools. Replies render in a scrollable conversation. The app builder checks the app and icon in both appearances.

![Widget gallery with local previews](docs/images/widgets.png)

Vela is an independent Linux desktop. Apple-only apps and services such as iMessage, FaceTime, iCloud sync and the Apple App Store are unavailable. This [verification record](VERIFICATION.md) distinguishes physical checks from isolated tests, including the current kernel limitations.

## Search, Control Center and the keyboard

Pull down in the middle of Home for [Search](https://sabino.pro/vela/guide.html#search). Type a few letters or a calculation. Pull down from the top edge for [Control Center](https://sabino.pro/vela/guide.html#controls), even over another app. Tap Wi-Fi or Bluetooth to see nearby connections. Tap an entry for details in Settings. Swipe up or tap outside to dismiss either panel.

In **Settings → Display &amp; Brightness**, choose Light, Dark or Automatic and set the keyboard separately. Turn **Settings → Keyboard → Character preview** on or off. Hold a letter to see a larger keycap. Flick down to type its small upper symbol. Vela hides previews in its password editor. External applications cannot tell this keyboard whether a field is sensitive. The globe switches between number and punctuation hints and Portuguese alternatives. Vela uses a native Linux keyboard. The microphone shortcut opens Codex Voice and waits for your input.

![Search over Home, landscape with a dark keyboard and sample data](docs/images/search-home.png)

## Ask Codex to build an app

Open **Codex → Account → Setup** to check the four skills and microphone card. Tap **Test workspace** to check shell permissions offline. The workspace sandbox is the public default. It needs a [compatible kernel](kernel/BUILD.md).

On kernels without namespaces, **Settings → Codex → Direct shell access** is an explicit opt-in. It runs new commands in a conversation or Terminal as **codexmini**, without Codex filesystem or network isolation. Commands can read and change anything accessible to that user, including its sign-in files. Only enable this for projects you trust. The root command tool still asks for approval. Return to **Setup → Test direct shell** for a signed-out app-server write test. Turn the setting off and close any existing Terminal sessions to return to the sandbox.

In a new chat try “Build a weekly habit tracker, give it an icon, test it and install it here.” The [touch SDK](sdk/touch/) checks the drawings and app tests, then installs on Home and in App Library → My apps. Ask for an app that reads battery and brightness or checks a JSON service after a tap. See [Vitals](sdk/touch/vitals.lua), [Week](sdk/touch/week.lua), the [four skills](skills/) and the [walkthrough](https://sabino.pro/vela/guide.html#build).

Use Voice to choose experimental live audio or dictation with review. System status and built-in launches use local tool calls. A root command requires an unlocked, foreground review of that exact command. Its output is shared with the model. A swipe lock cannot authenticate the owner.

## Install Vela 1.3.1

Installer revision 1 fixes repeat installs on systems without a previous Settings app. It retains an original Settings executable and repairs a duplicate Vela shortcut if found. All deployed system files are identical to the initial 1.3.1 release.

From a Windows, macOS or Linux host, download [install.py](https://sabino.pro/vela/install.py). Run it with Python 3 and OpenSSH, replacing IPAD_ADDRESS with a known iPad address or alias.

```sh
python3 install.py IPAD_ADDRESS
```

If Vela already has the matching CLI, use `python3 install.py IPAD_ADDRESS --upgrade`. The same flag works with `install.sh`. The compact package stages in /tmp and checks the existing CLI digest before any installation. Use the full installer if the check fails.

Use `--check` to run only the device preflight or `--verify-only` to check the download locally. Supply `-i PATH` to select an SSH key. Confirm the iPad’s host key. On the tablet itself, download [install.sh](https://sabino.pro/vela/install.sh) and run `sh install.sh` as root. Both installers check the pinned release digest. The next normal labwc session picks up the desktop. Save the recovery command printed during installation.

## What ships in 1.3.1

| Component | Runtime behavior |
| --- | --- |
| [Desktop and lock](devices/a5/tools/desktop/mini/) | Event-driven C, Cairo, Pango and Wayland. The lock waits when the display is blank. The two default timers are 30 seconds idle and 10 seconds after wake. |
| [Store](docs/apps/index.json) | Convert, Sketch, Focus, Pairs, Glow and Trio. The six ARMv7 modules total 23,644 bytes and have build-time SHA-256 pins and local copies. |
| [SDK](sdk/) | Lua touch apps with device status, tap-triggered HTTP and JSON, plus a C ABI, starter, two-orientation player and ARM package command. See the [app sources](apps/). |
| [Codex](devices/a5/tools/desktop/mini/port/) | Independent ARM build of Codex 0.177.4. Chat starts the local app server on demand as codexmini. Model access and transcription use an online service. Use mini-check before sign-in. |
| [Browser and voice](native/) | An ephemeral single-tab GTK/WebKit browser with a separate user. Optional WebKit dependencies install on first use with confirmation. Eight-second dictation needs a working ALSA microphone and compatible account. |
| [Cascadia integration](UPSTREAM.md) | Network, time, Bluetooth, keyboard, shutdown, rotation and charging helpers. A separate build overlay covers the microphone, sensors, SGX, zram, USB and cache changes. |

## Reproduce and inspect

Open [ARMv7 on GitHub Actions](https://github.com/sabino/vela/actions/workflows/arm.yml) to build without using the tablet or a local workstation. Pushes and pull requests exercise the desktop, lock screen, SDK, games, device controls and audio on an Ubuntu runner with ARM emulation. Choose **Run workflow → rebuild** to cross-compile Codex from source. The **release** check uses the checksum-pinned CLI from the public package. Both run offline chat and voice tests with scripted responses. Neither needs a ChatGPT account.

Use the [build notes](devices/a5/tools/desktop/mini/README.md), [verification record](VERIFICATION.md) and [source attribution](UPSTREAM.md). The [installer templates](site/) and [site generator](scripts/site.py) produce the static website under docs. No analytics or server process is required. The site and catalog use GitHub Pages. Package downloads from the device use the public GitHub repository over HTTPS.

Vela is distributed under [GPLv2](LICENSE) with the notices for included dependencies. It is independent of Apple and OpenAI. It does not distribute iOS apps or Apple firmware.
