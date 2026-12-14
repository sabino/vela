# Vela

A native touch desktop and app platform for the first Wi-Fi iPad mini running Cascadia Linux. Vela keeps labwc and adds a Wayland home screen, a resident gesture lock, Settings, a small app store and a Codex workspace. This independent project builds on [Project Cascadia](https://github.com/rzxvx/Project-Cascadia).

[Install](https://sabino.pro/vela/install.html) · [App Store](https://sabino.pro/vela/store.html) · [Illustrated guide](https://sabino.pro/vela/guide.html) · [PDF](https://sabino.pro/vela/Vela-Guide.pdf) · [SDK](https://sabino.pro/vela/sdk.html) · [Release](https://github.com/sabino/vela/releases/tag/v1.1.0)

![Landscape Home, ARM test capture](docs/images/home.png)

## Hardware preview

The target is P105, Alpine ARMv7 hard-float and a working Cascadia labwc session. Existing iOS installations, partitioning, boot firmware and kernel deployment are outside the installer. Vela 1.1.0 and the subsequent motion and touch builds ran on a physical P105. See the [test record](VERIFICATION.md#physical-ipad-mini). Treat the slide lock as a gesture guard. It has no passcode.

## Home and motion

The current source adds two Home pages and a movable dock. Swipe sideways, or tap either page dot. Hold for just under half a second and drag an icon onto another to trade places. Pause at the edge to cross pages. Tap **Done** to finish. Settings → Display includes **Preview motion** and **Reduce motion**.

On the iPad the launcher uses OpenGL ES 2 on the PowerVR SGX543MP2. The [replay](https://sabino.pro/vela/images/motion.mp4) uses the same layout and timing with sample data on the software renderer. The [illustrated guide](https://sabino.pro/vela/guide.html#motion) covers both. The fixed v1.1.0 archive predates these changes. See [build instructions](devices/a5/tools/desktop/mini/README.md) for the source preview.

## Search, Control Center and the keyboard

Pull down in the middle of Home for [Search](https://sabino.pro/vela/guide.html#search). Type a few letters or a calculation. Pull down from the top edge for [Control Center](https://sabino.pro/vela/guide.html#controls), even over another app. Tap Wi-Fi or Bluetooth to see nearby connections. Tap an entry for details in Settings. Swipe up or tap outside to dismiss either panel.

In **Settings → Display**, choose Light, Dark or Automatic and set the keyboard separately. Flick down on a letter to type its small upper symbol. The globe switches between number and punctuation hints and Portuguese alternatives. Vela uses a native Linux keyboard. The microphone shortcut opens Codex Voice and waits for your input.

![Search over Home, landscape with a dark keyboard and sample data](docs/images/search-home.png)

## Ask Codex to build an app

Open **Codex → Account → Setup** to check the four skills and microphone card. Tap **Test workspace** to check shell permissions offline. See the [kernel notes](kernel/BUILD.md) if your current system lacks user namespaces.

In a new chat try “Build a weekly habit tracker, give it an icon, test it and install it here.” The [touch SDK](sdk/touch/) checks the drawings and app tests, then installs into App Library → My apps. See [Week](sdk/touch/week.lua), the [four skills](skills/) and the [walkthrough](https://sabino.pro/vela/guide.html#build).

Use Voice to choose experimental live audio or dictation with review. System status and built-in launches use local tool calls. A root command requires an unlocked, foreground review of that exact command. Its output is shared with the model. A swipe lock cannot authenticate the owner.

## One script

From a Windows, macOS or Linux host, download [install.py](https://sabino.pro/vela/install.py). Run it with Python 3 and OpenSSH, replacing IPAD_ADDRESS with a known iPad address or alias.

```sh
python3 install.py IPAD_ADDRESS
```

Use `--check` to run only the device preflight or `--verify-only` to check the download locally. Supply `-i PATH` to select an SSH key. Confirm the iPad’s host key. On the tablet itself, download [install.sh](https://sabino.pro/vela/install.sh) and run `sh install.sh` as root. Both installers check the pinned release digest. The next normal labwc session picks up the desktop. Save the recovery command printed during installation.

## What ships

| Component | Runtime behavior |
| --- | --- |
| [Desktop and lock](devices/a5/tools/desktop/mini/) | Event-driven C, Cairo, Pango and Wayland. The lock waits when the display is blank. The two default timers are 30 seconds idle and 10 seconds after wake. |
| [Store](docs/apps/index.json) | Convert, Sketch, Focus, Pairs, Glow and Trio. The six ARMv7 modules total 23,644 bytes and have build-time SHA-256 pins and local copies. |
| [SDK](sdk/) | A C ABI, starter, two-orientation player and an ARM package command. See the [app sources](apps/). |
| [Codex](devices/a5/tools/desktop/mini/port/) | Independent ARM build of Codex 0.177.4. Chat starts the local app server on demand as codexmini. Model access and transcription use an online service. Use mini-check before sign-in. |
| [Browser and voice](native/) | An ephemeral single-tab GTK/WebKit browser with a separate user. Optional WebKit dependencies install on first use with confirmation. Eight-second dictation needs a working ALSA microphone and compatible account. |
| [Cascadia integration](UPSTREAM.md) | Network, time, Bluetooth, keyboard, shutdown, rotation and charging helpers. A separate build overlay covers the microphone, sensors, SGX, zram, USB and cache changes. |

## Reproduce and inspect

Open [ARMv7 on GitHub Actions](https://github.com/sabino/vela/actions/workflows/arm.yml) to build without using the tablet or a local workstation. Pushes and pull requests exercise the desktop, lock screen, SDK, games, device controls and audio on an Ubuntu runner with ARM emulation. Choose **Run workflow → rebuild** to cross-compile Codex from source. The **release** check uses the checksum-pinned CLI from the public package. Both run offline chat and voice tests with scripted responses. Neither needs a ChatGPT account.

Use the [build notes](devices/a5/tools/desktop/mini/README.md), [verification record](VERIFICATION.md) and [source attribution](UPSTREAM.md). The [installer templates](site/) and [site generator](scripts/site.py) produce the static website under docs. No analytics or server process is required. The site and catalog use GitHub Pages. Package downloads from the device use the public GitHub repository over HTTPS.

Vela is distributed under [GPLv2](LICENSE) with the notices for included dependencies. It is independent of Apple and OpenAI. It does not distribute iOS apps or Apple firmware.
