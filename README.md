# Vela

A native touch desktop and app platform for the first Wi-Fi iPad mini running Cascadia Linux. Vela keeps labwc for window composition and supplies the Home screen, system bar, a resident gesture lock, Settings, a small app store and a Codex workspace. This independent project builds on [Project Cascadia](https://github.com/rzxvx/Project-Cascadia).

[Install](https://sabino.pro/vela/install.html) · [App Store](https://sabino.pro/vela/store.html) · [Illustrated guide](https://sabino.pro/vela/guide.html) · [PDF](https://sabino.pro/vela/Vela-Guide.pdf) · [SDK](https://sabino.pro/vela/sdk.html) · [Release](https://github.com/sabino/vela/releases/tag/v1.8.0)

![Landscape Home, ARM test capture](docs/images/home.png)

## Hardware preview

The target is P105, Alpine ARMv7 hard-float and a working Cascadia labwc session. Existing iOS installations, partitioning, boot firmware and kernel deployment are outside the installer. See the P105 [test record](VERIFICATION.md#vela-180-on-the-p105). Treat the slide lock as a gesture guard. It has no passcode.

## Vela 1.8.0

Download the [ARMv7 release](https://github.com/sabino/vela/releases/tag/v1.8.0) or [build from source](devices/a5/tools/desktop/mini/README.md). Use **--compact** to install the compressed executable, or **--upgrade** if this release’s executable is already on the iPad.

### Scrolling and text

Flick a list to let it glide. Touch it to stop. The stopping tap leaves the row alone. App Store, World Clock, App Library, Settings, the process and services tables, the Photos grid and long documents share this behavior. Reduce Motion turns off coasting.

In Notes, hold a line and slide your finger to place the cursor. Double-tap a word, drag the handles and use the edit menu. The same controls work in Codex conversations and the composer, local text editors, file previews and apps that use the [Vela SDK](sdk/). Third-party Linux windows retain their own gesture handling.

![Vela selection in a sample note](docs/images/text-word.png)

The separate [Vela manager for iOS 9.3.5](ios-storage/) opens Linux, shows startup checks and storage, and can switch between two verified kernels on a provisioned P105. It shares the existing Cascadia app registration. Device-specific boot images, credentials and firmware stay on the owner's equipment. See [the driver build notes](kernel/BUILD.md) for hardware decoding.

![Vela on iOS with example storage and startup status](docs/images/vela-manager.png)

* **Multi-touch.** Use up to ten fingers in Freeform or Sketch. Expand the Freeform canvas with the diagonal arrows. Pinch in Photos, Camera, Magnifier and YouTube. In Photos, double-tap to zoom and drag to pan. Individual apps decide which gestures they support.
* **Folders.** Hold an app on the grid until it moves. Pause over another icon and lift when it expands. Tap the suggested name to rename the folder. Reorder apps, swipe through pages or drag an app out. A second finger can change Home pages while you carry an icon.
* **Web Lite.** The included [NetSurf build](lite/) handles simple reading and search in about 3 MB of installed files on a system with GTK. The optional LibreWolf browser handles sites that require JavaScript.

![Web Lite running on the P105](docs/images/web-lite.png)

* **Home and the status bar.** Press Home to return to the page you left. A separate press while on the grid glides back to page one. Swipe across pages, drag icons or tap the clock and battery. The first five positions belong to the dock. App Library and Search share the same catalog as Home. It includes trusted Linux desktop entries, installed store modules and validated personal apps. When both SuperTux launchers are available, Home uses touch controls. The separate keyboard version remains in App Library.
* **App Switcher.** Double-press Home or slowly swipe up. The current screen shrinks into its card. Home waits 340 ms for a second press. Swipe sideways through the previews. Press Home once in the switcher to return to the same view. Flick a card up to dismiss it or choose Close All. The green mark means running, amber means paused. Swipe in from the left edge to alternate between apps. [Watch the gesture demo](https://sabino.pro/vela/Switcher.mp4).
* **Live indicators.** Settings → Status Bar controls RAM use, CPU load, storage busy time and running user apps independently. Tap a reading for Task Manager. Settings → General → About shows the actual renderer, kernel and available H.264 hardware. A recent card alone does not count as a running app. A busy flash queue can delay even a small save.
* **YouTube.** This [native ARMv7 player](opaline/) adapts the iOS 9 Opaline layout. Tap YouTube or find it in App Store. Search public videos, follow channels, queue clips and resume playback. Choose **Quality** for 720p and 1080p when the video offers a compatible H.264 stream. Quality also shows the active decoder. Compatible P105 kernels can use VXD390. The player can lower the resolution if video falls behind the audio. Scroll beneath the mini-player without covering the picture. Video stays in view above the details in portrait and beside Up next in landscape. History and the optional passcode verifier stay on this device.
* **Task Manager.** See live process, CPU, memory, disk and network data. Memory reports the size of compressed swap and the RAM it uses. Settings → Services lists session and system services. Switches control six supported helpers. Remote access and essential hardware remain protected.
* **App Store.** Find installed Linux programs, including SuperTux, Neverball and Screenpad where available. A minus sign and confirmation remove apps from Vela. Get puts them back without losing their documents.
* **Widgets.** Hold an icon or empty space and tap Add Widget. Clock, Batteries, Codex, Calendar, Notes, Storage, Wi-Fi and Weather use the same gesture system. Move, resize or remove a widget in edit mode. Layout changes go through an ordered save queue.
* **Settings.** Scroll the sidebar or use its search field. Swipe to browse long lists in Apps, App Library, Notes, Photos, Files, Clock, Search and both columns of the Codex picker. Choose an appearance schedule, wallpaper, app icon style, text weight, keyboard settings, gestures and media permissions. Vertical speaker and brightness controls are in Control Center.
* **Apps.** Camera uses the two P105 V4L2 devices. Shots use the preview dimensions. Tap the FPS control in Video to choose 15 fps for smaller files or 30 fps for smoother motion. Both modes pair Motion JPEG with 24 kHz mono PCM in AVI files. Allow Microphone before recording. Each clip is limited to 60 seconds or 28 MiB. Tap the thumbnail to see the most recent shot, then Camera in the upper left to return with the same lens and zoom. Photos can play both new and older silent clips. Camera settings include a boost for quiet recordings and Auto FPS for dim light. Freeform updates only the changed part of a stroke on the GPU and saves nearby edits together. Photos has favorites and a recoverable bin. Notes supports checklists, pinning and 32 local entries. Files, Books, Music, Voice Memos, Journal, Contacts, Reminders, Freeform, Games, Shortcuts and Tips share the native shell. Maps opens OpenStreetMap in Browser. Weather sends a city query and selected coordinates to [Open-Meteo](https://open-meteo.com/) on request. Review the provider’s [noncommercial terms](https://open-meteo.com/en/terms) before distribution.
* **Codex.** Tap the title in chat to choose a model and one of its supported effort levels. The picker reads the existing account catalog when available. Refresh asks the [local app server](https://developers.openai.com/codex/app-server/) for current choices. Tap the two lines for recent chats, the pencil for a new one and + for project tools. Replies render in a scrollable conversation. The app builder checks the app and icon in both appearances.

![Widget gallery with local previews](docs/images/widgets.png)

Vela is an independent Linux desktop. Apple-only apps and services such as iMessage, FaceTime, iCloud sync and the Apple App Store are unavailable. This [verification record](VERIFICATION.md) distinguishes physical checks from isolated tests, including the current kernel limitations.

## Search, Control Center and the keyboard

Pull down in the middle of Home for [Search](https://sabino.pro/vela/guide.html#search). Type a few letters or a calculation. Pull down from the top edge for [Control Center](https://sabino.pro/vela/guide.html#controls), even over another app. Tap the Wi-Fi or Bluetooth switch to change power. Tap the chevron for nearby connections. Auto-join and start-at-boot settings stay unchanged. Tap an entry for details in Settings. Swipe up or tap outside to dismiss either panel.

In **Settings → Display &amp; Brightness**, choose Light, Dark or Automatic and set the keyboard separately. Turn **Settings → Keyboard → Character preview** on or off. Hold a letter to see a larger keycap. Flick down to type its small upper symbol. Vela hides previews in its Wi-Fi password editor and for recognized password, one-time-code and card fields in its touch browser. For other Linux apps and sites with custom fields, switch previews off before sensitive typing. The globe switches between number and punctuation hints and Portuguese alternatives. Vela uses a native Linux keyboard. The microphone shortcut opens Codex Voice and waits for your input.

![Search over Home, landscape with a dark keyboard and sample data](docs/images/search-home.png)

## Ask Codex to build an app

Open **Codex → Account → Setup** to check the four skills and microphone card. Tap **Test workspace** to check shell permissions offline. The workspace sandbox is the public default. It needs a [compatible kernel](kernel/BUILD.md).

On kernels without namespaces, **Settings → Codex → Direct shell access** is an explicit opt-in. It runs new commands in a conversation or Terminal as **codexmini**, without Codex filesystem or network isolation. Commands can read and change anything accessible to that user, including its sign-in files. Only enable this for projects you trust. The root command tool still asks for approval. Return to **Setup → Test direct shell** for a signed-out app-server write test. Turn the setting off and close any existing Terminal sessions to return to the sandbox.

In a new chat try “Build a weekly habit tracker, give it an icon, test it and install it here.” The [touch SDK](sdk/touch/) checks the drawings and app tests, then installs on Home and in App Library → My apps. Ask for an app that reads battery and brightness or checks a JSON service after a tap. See [Vitals](sdk/touch/vitals.lua), [Week](sdk/touch/week.lua), the [four skills](skills/) and the [walkthrough](https://sabino.pro/vela/guide.html#build).

Use Voice to choose experimental live audio or dictation with review. System status and built-in launches use local tool calls. A root command requires an unlocked, foreground review of that exact command. Its output is shared with the model. A swipe lock cannot authenticate the owner.

The Vela app server turns off automatic plugin and cloud connector discovery on this low-memory system. Project, device and local app-building tools stay available. Terminal launches keep their own configuration. A fresh live voice session and a model refresh avoid initializing SQLite history. Text conversations and resumed sessions still use the same account and project directory.

Fresh Voice sessions can reuse the existing text-model catalog. Helper aliases use a capped 256 KiB memory filesystem when the launcher finds an empty, private per-user folder. ChatGPT sign-in uses WebRTC with a temporary Opus audio helper. If prompted, tap **Get voice support** for a one-time installation of four pinned Alpine libraries. API-key connections use the app server’s WebSocket route. A call-only worker keeps the microphone and speaker moving independently of redraws. It bounds each queue and uses SpeexDSP echo cancellation where available. The microphone opens only after negotiation. Mute, leaving the app and locking all stop capture.

## LibreWolf on a 512 MiB tablet

Choose **App Store → Browser → Get**. Vela builds an optional read-only engine from [pinned Alpine packages](devices/a5/tools/desktop/mini/integration/browser/packages). Allow 280 MiB of free storage, at least 225 MiB of available memory and time for a long flash write. Removing the app icon retains the engine.

The default touch window uses LibreWolf’s Gecko renderer under the unprivileged **velaweb** account. Enter an HTTPS address or search, save a Favorite, zoom or search within a page. Tap an editable field to show the keyboard. For custom fields, use the keyboard icon in the system bar. The tab list holds up to 16 addresses with one live page. Switching tabs reloads a page and can lose form input. History lasts for the session. Close Browser normally to save Favorites.

For extensions and downloads, choose **••• → Desktop LibreWolf**. This closes the touch window and opens a separate profile. The desktop interface can take several minutes to load. Both profiles and caches use RAM. A clean desktop exit can export bookmarks and preferences up to 768 KiB each. Downloads use the browser account’s Downloads folder.

![LibreWolf with the touch toolbar on an isolated P105 test display](docs/images/browser-touch.png)

## Install Vela 1.8.0

The next normal labwc session starts one Vela shell. It does not start Waybar, the star wallpaper or a second keyboard. Installation preserves the previous session configuration and any original Settings program.

From a Windows, macOS or Linux host, download [install.py](https://sabino.pro/vela/install.py). Run it with Python 3 and OpenSSH, replacing IPAD_ADDRESS with a known iPad address or alias.

```sh
python3 install.py IPAD_ADDRESS --compact
```

The **--compact** option uses a 94.1 MiB read-only SquashFS image in place of the 226.3 MiB executable. It requires loop support and free staging memory. The launcher mounts it on startup. The same code, sign-in, history and project files are used. Omit the flag for a conventional installation. If the matching CLI from 1.4.1, 1.4.2, 1.5.0, 1.6.0 or 1.7.0 is already present, choose `--upgrade` to transfer only the desktop package. The same flags work with `install.sh`. A prior 1.4.0 CLI requires one full or compact installation of 1.8.0.

Use `--check` to run only the device preflight or `--verify-only` to check the download locally. Supply `-i PATH` to select an SSH key. Confirm the iPad’s host key. On the tablet itself, download [install.sh](https://sabino.pro/vela/install.sh) and run `sh install.sh` as root. Both installers check the pinned release digest. The next normal labwc session picks up the desktop. Save the recovery command printed during installation.

## What ships in 1.8.0

| Component | Runtime behavior |
| --- | --- |
| [Desktop and lock](devices/a5/tools/desktop/mini/) | Event-driven C, Cairo, Pango and Wayland. The lock waits when the display is blank. The two default timers are 30 seconds idle and 10 seconds after wake. |
| [Store](docs/apps/index.json) | Convert, Sketch, Focus, Pairs, Glow and Trio. The six ARMv7 modules total 24,576 bytes and have build-time SHA-256 pins and local copies. |
| [SDK](sdk/) | Reusable Lua lists, grids and text views, plus device status, tap-triggered HTTP and JSON. VelaKit provides a C API and an Objective-C delegate adapter for development. See the [app sources](apps/). |
| [Codex](devices/a5/tools/desktop/mini/port/) | Independent ARM build of Codex 0.177.4. Chat starts the local app server on demand as codexmini. Model access and transcription use an online service. Use mini-check before sign-in. |
| [Web Lite](lite/) | The included GTK and NetSurf reader supports links, search, tabs, touch scrolling and pinch. Its JavaScript engine is disabled. Use LibreWolf for script-heavy sites. |
| [Browser and voice](native/) | Browser → Get installs the optional Alpine ARMv7 LibreWolf engine in a read-only image. Website previews use the separate WebKit view. Dictation and live voice need audio, connectivity and eligible account access. |
| [Cascadia integration](UPSTREAM.md) | Network, time, Bluetooth, keyboard, shutdown, rotation and charging helpers. A separate build overlay covers the microphone, sensors, SGX, zram, USB and cache changes. |

## Reproduce and inspect

Open [ARMv7 on GitHub Actions](https://github.com/sabino/vela/actions/workflows/arm.yml) to build without using the tablet or a local workstation. Pushes and pull requests exercise the desktop, lock screen, SDK, games, device controls and audio on an Ubuntu runner with ARM emulation. Choose **Run workflow → rebuild** to cross-compile Codex from source. The **release** check uses the checksum-pinned CLI from the public package. Both run offline chat and voice tests with scripted responses. Neither needs a ChatGPT account.

Use the [build notes](devices/a5/tools/desktop/mini/README.md), [verification record](VERIFICATION.md) and [source attribution](UPSTREAM.md). The [installer templates](site/) and [site generator](scripts/site.py) produce the static website under docs. No analytics or server process is required. The site and catalog use GitHub Pages. Package downloads from the device use the public GitHub repository over HTTPS.

Vela is distributed under [GPLv2](LICENSE) with the notices for included dependencies. [Opaline](opaline/NOTICE.md) is a separate GPLv3 program with its own build and licensing terms. It is independent of Apple and OpenAI. It does not distribute iOS apps or Apple firmware.
