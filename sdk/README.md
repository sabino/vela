# Vela SDK 1

Personal Lua apps can use the [touch API](touch/README.md) for up to ten independent contacts. The checksum-pinned Sketch module demonstrates the native C path. In its drawing region, call `vela_contact_slot(event)` and check for a nonnegative result. Slots run from 0 through 9. Use `vela_contact_phase(event)` to get `TOUCH`, `MOVE` or `RELEASE`. Keep a separate stroke per slot. Slot zero preserves the original event codes. The size and calling convention of `Mini` are unchanged.

Run the following from the root of the SDK archive or repository as a regular Linux user.

```sh
sdk/vela new counter
sdk/vela test counter 920 920 920
sdk/vela preview counter 920 921
sdk/vela run counter
sdk/vela build counter
```

The first test counts three taps. The preview then demonstrates a reset. Look for preview.png and portrait.png in the project directory. The optional live player uses SDL2 on your development machine. Press R to rotate the preview, D to switch themes, S to save the current frame and Escape to quit. Mouse clicks and touch dispatch through the same hit targets. The build writes counter.pkg for the iPad's ARMv7 hard-float ABI. Zig supplies the cross compiler automatically. If preferred, set CROSS to the path of an Alpine musleabihf compiler. The SDK checks architecture, VFP arguments, size and the exported run function. It leaves the previous output intact on a failed build.

The build needs Bash, Zig or an ARM compiler, and GNU binutils. The local player needs a C compiler, pkg-config, Wayland scanner and protocols, plus development files for Wayland client, Pango, Cairo, Fontconfig, GLib, xkbcommon, libcurl, libjpeg-turbo and json-c. Use VELA_DARK=1 for a dark noninteractive preview. The starter uses the appearance-aware VELA_LABEL, VELA_CARD, VELA_ACCENT, VELA_BACKGROUND, VELA_GREEN and VELA_SECONDARY colors. The player runs native code as your own user. Only load trusted code.

See [the SDK guide](https://sabino.pro/vela/sdk.html) for the C API, touch targets and review process. The store permits only reviewed modules pinned into a desktop release. This archive includes the player sources, C ABI, six sample apps, Inter and its license. It does not include an OS installer or private credentials.
