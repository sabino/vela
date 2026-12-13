# Touch SDK

Vela includes a local Lua 5.4 runner for personal apps. Each app is a UTF-8 source file with an icon, a drawing function, a tap handler and tests. The runner links GTK 3 and Cairo, so the iPad needs neither a compiler nor a browser to create this kind of app. It redraws after an input or resize and exits when you tap Done. The Store uses the separate [reviewed native module SDK](../README.md).

## First app

Tap Codex → Make an app. Ask for a habit tracker with its own icon, test both screen sizes and install it in My apps. The [app builder skill](../../skills/vela-app-builder/SKILL.md) teaches Codex the workflow. The editable version stays in Projects. Open the result through App Library → My apps.

For manual development, enter the project account from the desktop terminal and use the same commands as the builder.

    su -s /bin/sh codexmini
    cd /home/mini/Projects
    vela-app new count
    vela-app check count
    vela-app install count
    vela-app list

Edit count.lua and repeat check and install to publish a local update. Check writes count-icon.png, count-landscape.png and count-portrait.png. Install packs the validated source and fixed-size pixel data into VelaApps/count.vela. The desktop reads just the header and pixels. A separate process drops privileges to codexmini before reading app code. The project runner can use its Wayland connection to present its own window. This runtime is designed for personal source you trust. Review code before installing.

To try [Week](week.lua), copy the example into an unused project file as codexmini.

    cp -i /usr/local/share/vela/week.lua week.lua
    vela-app check week
    vela-app install week

Run vela-app remove week to remove the launcher and package. week.lua and VelaApps/week.state remain. To recover a lost source, vela-app read week prints the source embedded in the installed app. The touch update tool checks for conflicting hand edits. The manual install command intentionally replaces the package with the checked local source.

## Drawing contract

| Function | Purpose |
| --- | --- |
| title | A short string of up to 24 printable characters and 63 UTF-8 bytes |
| icon() | Draw an 80 × 80 square. Vela rounds the corners. |
| draw(w,h) | Draw the current content area, below the native title bar. |
| tap(x,y,w,h) | Handle a release. Coordinates are relative to the content area. |
| test() | Exercise real app logic with assert. Check, create, update and install run this after both render passes. |
| rect(x,y,w,h,r,color) | Fill a rounded rectangle. |
| circle(x,y,r,color) | Fill a circle. |
| line(x1,y1,x2,y2,width,color) | Draw a line with round caps. |
| text(label,x,y,size,color,weight) | Center a label at the point. The optional weight defaults to 500. |
| save(value) | Persist a UTF-8 string up to 16 KiB. The next launch receives it in state. Saves are disabled during checks. |

Use 0xRRGGBB colors. Layouts should adapt to available space. The two render passes use 1024 × 670 and 768 × 926. Keep hit targets at least 48 pixels wide. The runtime limits Lua source to 256 KiB, the Lua heap to 8 MiB, and each callback to 1.5 million VM instructions and 4096 drawing operations. No filesystem, network, operating-system, package, debug or dynamic-loading API is exposed to Lua. The drawing API has no continuous update timer.

## Workstation checks

Use a normal account with GTK 3 and Lua 5.4 development packages, a C compiler and pkg-config. From the repository root run the following.

    cc -Os -Isdk/touch native/touch.c -o /tmp/vela-app $(pkg-config --cflags --libs gtk+-3.0 lua5.4) -lm
    cd sdk/touch
    /tmp/vela-app check week
    /tmp/vela-app install week
    /tmp/vela-app open week

The ARM build uses scripts/touch-build.sh with the same ARM Alpine image as the browser build and the checksum-pinned Lua source. The app runner embeds the Lua library and distributes its license. The test procedure is in [the verification record](../../VERIFICATION.md).
