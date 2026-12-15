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

## VelaKit controls

Include [VelaKit.h](VelaKit.h) in a C or Objective-C host with Cairo and Pango. The headers share the shell’s scroll recognizer, reusable rows, hit testing, cursor positions, selection shapes and menus. The module ABI stays at version 1. Lua projects use [ui.list and ui.textView](touch/README.md#scrolling-selection-and-editing) and need no compiler on the iPad.

* Zero-initialize a `VelaCollectionView`. Call `vela_collection_reload` with bounds, count, column count and row height, a data source and a content revision. Native indexes start at zero. Draw cells using the provided Cairo context and bounds. Retain the data source until disposal.
* Pass monotonic millisecond samples to `vela_collection_begin`, `vela_collection_move` and `vela_collection_end`. During coasting advance `view.scroll` from the display callback with `vela_scroll_advance`. Stop scheduling frames when `view.scroll.coast` clears. Draw with `vela_collection_draw`. Release pixels with `vela_collection_dispose`.
* `VelaTextLayout` borrows the actual Pango layout, its drawing origin and the viewport. Keep the layout alive. Pass input to `vela_text_begin`, `vela_text_move` and `vela_text_lift`. At the pending deadline call `vela_text_hold`. Pass cancelled gestures to `vela_text_cancel`. The offsets given by `vela_text_start` and `vela_text_end` are UTF-8 bytes. The host owns editing, clipboard access and storage.
* For long passages, build a `VelaTextLines` index after reflow and paint the visible lines with `vela_text_lines_draw`. Clear the table with `vela_text_lines_clear` on disposal. Supply GPU primitives through `vela_text_decorate`, or use `vela_text_shape`, `vela_text_paint_menu` and `vela_text_paint_loupe` with Cairo.

### Objective-C example

[The executable example](../tests/components.m) binds a data source and a delegate, then selects an item, scrolls through a collection of 50,000 entries and stops it with a tap. The caller owns the binding and both delegates. Use a Linux development machine with Clang, the GNU Objective-C runtime and Cairo and Pango development files.

```sh
clang tests/components.m -o components $(pkg-config --cflags --libs pangocairo) -l:libobjc.so.4 -lm
./components
```

The tablet uses the same controls through C and Lua. The desktop installer adds no Objective-C runtime to the iPad.
