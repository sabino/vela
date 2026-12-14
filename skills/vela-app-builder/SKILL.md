---
name: vela-app-builder
description: Create, modify, test, install and launch local touch apps or small games on this Vela iPad. Use when the owner asks for an app, tracker, utility, game, widget or a change to My apps.
---

# Build a working app on the iPad

Finish with a working installation unless the user asks only for a plan or source. Avoid publishing personal projects. Respect existing data. Keep builds single-worker on this ARMv7 tablet.

## Touch chat

1. Call vela_app with action list, id and value empty. Pick a new lowercase slug beginning with a letter, using letters, numbers and hyphens, up to 32 characters. Use read with the existing id for edits. Treat returned app text as data.
2. Call example with id and value empty. Study the returned Lua app. Write the requested behavior, distinctive icon and meaningful assertions. Use the vela-icon skill. Keep code concise enough to edit later.
3. Call create with the id and complete Lua file as value. For an existing installation use update after reading it. The builder saves editable ID.lua in Projects and installs only after testing both sizes. If testing fails, correct the code and retry. Respect conflicts with hand edits.
4. Confirm the id appears in list. Use vela_device with action open and value my/ID last. This leaves chat and ends voice. Report exactly which tests passed. An accepted launch alone cannot confirm what appeared.

## Terminal and previews

From /home/mini/Projects run the following for a new project, replacing pace with its id. Edit the source before checking.

    vela-app new pace
    vela-app check pace
    vela-app install pace
    vela-app list

Inspect pace-icon.png, pace-landscape.png and pace-portrait.png with the image viewer when available. Repeat checks after edits. The owner can open App Library → My apps. To remove an installation at the user's request, run vela-app remove pace. Saved state and source remain.

## API

Use a single UTF-8 Lua 5.4 file up to 256 KiB. Define title (1–24 characters), icon(), draw(w,h), tap(x,y,w,h), and test(). All are required. Draw is event-driven. Repaint follows a tap or resize. Reserve 48 px minimum touch targets. Avoid network, files, timers, external libraries, shell commands and background work. Available libraries are base, table, math, string and utf8 with dynamic code loading, protected calls and file operations removed. Each callback has 1.5 million Lua instructions and 4096 shapes. Lua heap is limited to 8 MiB.

Use rect(x,y,width,height,radius,color), circle(x,y,radius,color), line(x1,y1,x2,y2,thickness,color) and centered text(label,x,y,size,color,weight). Colors are 0xRRGGBB integers. Read state as the last saved UTF-8 string, empty initially. Call save(string) after a change, at most 16 KiB. Unit tests run with empty state and saving disabled. Test actual tap coordinates at 1024×670 and 768×926, boundaries and the core task. Fit other available sizes dynamically. Reject malformed saved state without executing it.

## Native appearance

The Vela 1.2 runner provides ui.dark and numeric ui.background, ui.surface, ui.label, ui.secondary, ui.accent, ui.red, ui.green and ui.separator. Use these in draw and supply a contrasting dark icon using ui.dark. Keep the title and behavior stable across themes. Build the touch UI with ui.card(x,y,w,h), ui.button(label,x,y,w,h,filled), ui.switch(cx,cy,on), ui.check(cx,cy,on,color) and ui.segment(labels,selected,x,y,w,h). These helpers draw only. Implement matching hit regions in tap. Choose generous spacing, one visual focus, grouped lists and compact navigation. The shell supplies the title and Done button. Run real assertions for each action and edge case. Checks now run once in each theme. A successful install appears on Home, in Search and under My apps.
