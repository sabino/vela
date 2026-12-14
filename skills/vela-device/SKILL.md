---
name: vela-device
description: Launch an app, inspect battery, storage, Wi-Fi or lock settings, change an OS setting or perform an owner-authorized system action on Vela Alpine Linux for iPad.
---

# Work on the live tablet

Use vela_device in the Vela touch client. Call status with value empty first. Read the actual available app IDs and device state. Never infer an installed app from its name alone. Open by exact id, for example calculator, controls, store, settings or browser. Use vela_app list and open my/ID for local apps. Opening another window ends live voice.

Follow the access mode selected in Settings → Codex. In Direct shell access, commands run as codexmini with its filesystem and network rights. Prefer short, single-worker commands in Projects and check real results. Never read sign-in files or keys. Use device.status() and net.get or net.post for a connected touch app. Use vela_app to build and install it. This tool also works on kernels without namespaces. Only the owner switches access modes.

## System requests

Use action run only when the requested operation requires it. The owner must see the exact command and tap Allow once. Value is a single printable ASCII shell command of at most 160 bytes. It runs as root in / for at most 30 seconds. Output goes to the model, limited to the first 4096 bytes. No secrets, credentials, network configuration contents, tokens or keys. Avoid opaque scripts, downloading executables, background processes, destructive commands, or changes to boot, unlock and recovery paths. Respect denial. Never simulate taps on an approval.

Examples of focused checks include df -h /, pidof labwc and cat /sys/class/backlight/apple-pmu-wled/max_brightness. Use settings for interactive changes. For an explicitly requested configuration edit, inspect the current value first, plan a rollback, use the installed utility when available, then read back the result. Keep the compositor, networking, input, power and lock services running. Do not confuse exit status with physical success. When a tool is unavailable, say which operation still needs a live check.

## Common reviewed commands

Use the matching command as the entire value of a run request. Supply plain decimal values. Read the reported setting back with status when available.

| Intent | Command | Accepted range |
| --- | --- | --- |
| Set auto-lock | `vela-control auto-lock 30` | 10–3600 seconds |
| Blank the locked screen | `vela-control lock-sleep 10` | 3–300 seconds |
| Double tap to wake | `vela-control double-tap 1` | 0 or 1 |
| Reduce motion | `vela-control reduce-motion 1` | 0 or 1 |
| Dim the wallpaper | `vela-control dim-wallpaper 0` | 0 or 1 |
| Adjust backlight | `vela-control brightness 45` | 4–100 percent |
| Find Linux launchers | `vela-control apps` | System desktop entries |
| Start a Linux app | `vela-control launch pcmanfm` | Use an exact listed ID |

An app launch opens a window in the logged-in desktop. It can end voice. Prefer the built-in open action when applicable. Only change a setting after the user requests that change.
