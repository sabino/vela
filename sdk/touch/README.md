# Touch SDK

Vela includes a local Lua 5.4 runner for personal apps. Each app is a UTF-8 source file with an icon, a drawing function, an input handler and tests. The runner links GTK 3 and Cairo, so the iPad needs neither a compiler nor a browser to create this kind of app. It redraws after an input or resize and uses the entire work area. Press Home to leave, or swipe its card up in the App Switcher to close it. The Store uses the separate [reviewed native module SDK](../README.md).

## First app

Tap Codex → Build an app. Ask for a habit tracker with its own icon, test both screen sizes and install it in My apps. The [app builder skill](../../skills/vela-app-builder/SKILL.md) teaches Codex the workflow. The editable version stays in Projects. Open the result on Home, in Search or through App Library → My apps.

For manual development, enter the project account from the desktop terminal and use the same commands as the builder.

    su -s /bin/sh codexmini
    cd /home/mini/Projects
    vela-app new count
    vela-app check count
    vela-app install count
    vela-app list

Edit count.lua and repeat check and install to publish a local update. Check writes count-icon.png, count-landscape.png and count-portrait.png plus count-dark-icon.png, count-dark-landscape.png and count-dark-portrait.png. Install packs the validated source and fixed-size pixel data into VelaApps/count.vela. The desktop reads just the header and pixels. A separate process drops privileges to codexmini before reading app code. The project runner can use its Wayland connection to present its own window. This runtime is designed for personal source you trust. Review code before installing.

To try [Week](week.lua), copy the example into an unused project file as codexmini.

    cp -i /usr/local/share/vela/week.lua week.lua
    vela-app check week
    vela-app install week

Run vela-app remove week to remove the launcher and package. week.lua and VelaApps/week.state remain. To recover a lost source, vela-app read week prints the source embedded in the installed app. The touch update tool checks for conflicting hand edits. The manual install command intentionally replaces the package with the checked local source.

## System appearance and controls

The runner sets <code>ui.dark</code> at launch. The title must be the same in both modes. Pick colors from <code>ui.background</code>, <code>ui.surface</code>, <code>ui.label</code>, <code>ui.secondary</code>, <code>ui.separator</code>, <code>ui.accent</code>, <code>ui.red</code> and <code>ui.green</code>. They are numeric RGB values for all drawing primitives. Define the foreground and background of icon() using ui.dark. If they differ, the installer adds a fixed-size ID.night next to ID.vela. Earlier packages continue to work.

| Helper | Use |
| --- | --- |
| ui.card(x,y,w,h) | A grouped, rounded surface |
| ui.button(label,x,y,w,h,filled) | A filled primary or plain secondary action |
| ui.switch(cx,cy,on) | A centered switch |
| ui.check(cx,cy,on,color) | A round checkmark with optional accent |
| ui.segment(labels,selected,x,y,w,h) | Up to eight choices, indexed from one |

Controls draw in the callback’s own budget. Handle the same regions in the input callback and test them in both orientations. A complete check and install run the source in fresh VMs in both themes.

## Scrolling, selection and editing

Run the included [Field Notes example](components.lua) in a fresh project as codexmini. The notebook in this example saves to the project’s private state.

    cd /home/mini/Projects
    vela-app example components > fieldnotes.lua
    vela-app check fieldnotes
    vela-app install fieldnotes

Use a stable, unique `id` and integer `x`, `y`, `width` and `height` inside `draw(w,h)`. Touches claimed by a control do not also trigger `tap` or `touch`. Keep the normal input handler for the rest of the screen. A control must be at least 44 points wide and tall. Keep up to five controls within the visible screen and leave room for the keyboard at compact heights. A control that leaves the layout gives up its cache.

```lua
local current, note = 1, state
local function choose(index) current = index end
local function cell(index,x,y,width,height)
  local color = index == current and ui.accent or ui.label
  text("Entry " .. index,x+18,y+height/2,17,color,550,"left",width-36)
end
function draw(w,h)
  rect(0,0,w,h,0,ui.background)
  local side=math.floor(w*.36)
  ui.list{id="entries",x=12,y=28,width=side-20,height=h-56,
    count=50000,rowHeight=56,revision=current,
    displayCell=cell,didSelect=choose}
  ui.textView{id="notebook",x=side+6,y=28,width=w-side-18,height=h-56,
    text=note,fontSize=19,didChange=function(value) note=value;save(value) end}
end
function tap() end
```

* `ui.list` draws reusable rows. Set `columns` to build a grid. Use one-based item indexes, 44–512 point rows and up to 12 columns, with at least 44 points per column. Only visible rows and a bounded number of nearby rows stay in memory. Keep `displayCell` pure. The layout gives it the cell bounds in the current drawing surface. The y coordinate can start at zero for a cached row. Update the integer `revision` when row content or styling changes.
* `didSelect(index)` runs on an intentional release. A touch on a moving list stops it. Dragging, cancelling or touching to stop never opens a row. The delegate has the same network permissions as a tap. A list accepts 0–1,000,000 records subject to the visible row memory budget. No Lua table of empty records is needed.
* `ui.textView` lays out UTF-8 with a 12–42 point `fontSize`. Omit `didChange` for a selectable, read-only passage up to 16 KiB. Provide `didChange(text)` to edit up to 4 KiB. Update the value you pass back. The system keyboard follows focus and supports Undo, Redo and Paste. Double-tap to select a word. Hold and slide to position the cursor. Drag a handle near the edge to scroll. Use a native password field for secrets.
* Both controls return their vertical offset in points. `background`, `color` and `accent` are RGB integers. The runner reads appearance and reduced motion at launch. `ui.reduceMotion` is true in Reduce Motion or Low Power Mode. A per-view `reduceMotion=true` also disables momentum.
* `text(value,x,y,size,color,weight,alignment,maxWidth)` accepts optional `"left"`, `"center"` or `"right"` alignment and an ellipsis width. `polygon({x1,y1,x2,y2,x3,y3},color)` fills a closed outline of 3–128 points. Cell drawing shares the normal frame budget.

## Read the iPad and connect to a service

[Vitals](vitals.lua) is a complete example. Its device readings stay on the iPad. Tapping **Check for Updates** requests a small version file from sabino.pro. For a fresh personal copy, run these commands in Projects as codexmini.

    vela-app example vitals > my-vitals.lua
    vela-app check my-vitals
    vela-app install my-vitals

| Helper | Behavior |
| --- | --- |
| device.status() | Returns live=true in an open app. Battery and brightness are percentages. The fields are battery, brightness, power, wifi (link up), temperature (°C) and freeMiB (project volume). Handle missing fields. During previews and installation it returns only live=false. |
| net.get(url, tag) | Starts an asynchronous HTTP GET. |
| net.post(url, body, tag) | Sends a UTF-8 string as application/json. Use json.encode(table) to create a body. |
| response(tag, status, body, err) | The app defines this callback. Status 0 means a connection or data error. Check for a successful HTTP status before parsing. An automatic redraw follows. |
| json.encode(value), json.decode(text) | Return a result or nil plus an error. Arrays start at 1, json.array() makes an empty array and json.null represents null. Tables with string keys become objects. Limit nested data to 16 levels and 4,096 values. |

Only a live tap or the end of a touch can start a request. It returns true when queued, or nil and a reason immediately. One request can be outstanding per app. URLs are limited to 2,048 bytes, optional tags to 64 bytes, and request and response bodies to 64 KiB each. Connections have a three-second deadline and transfers an eight-second total limit. HTTPS checks certificates. Plain HTTP is available for local equipment. It exposes traffic to the network. Credentials in URLs and automatic redirects are disabled. Show the destination and what will be shared before sending. Never embed tokens in a project.

For a sensor on your own network, set the endpoint to its actual address. Keep the last useful reading visible on errors. A minimal pair of handlers looks like this.

    function tap(x, y, w, h)
      if x < 32 or x > 220 or y < 40 or y > 96 then return end
      local ok, why = net.get(endpoint, "sensor")
      status = ok and "Reading…" or why
    end
    function response(tag, code, body, err)
      if tag ~= "sensor" then return end
      local data = code == 200 and json.decode(body)
      if type(data) == "table" and type(data.value) == "number" then
        reading, status = data.value, "Updated"
      else
        status = err or "No reading"
      end
    end

Draw the button in the same rectangle and exercise response with sample data in test(). The checker refuses network requests, including calls made by test() or icon(). The runtime reuses libcurl and json-c. It starts a worker only for an outstanding request.

## Drawing contract

| Function | Purpose |
| --- | --- |
| title | A short string of up to 24 printable characters and 63 UTF-8 bytes |
| icon() | Draw an 80 × 80 square. Vela rounds the corners. |
| draw(w,h) | Draw the current content area, below the native title bar. |
| tap(x,y,w,h) | Handle a single release when the app has no touch handler. Coordinates are relative to the content area. |
| touch(phase,id,x,y,w,h) | Receive up to ten contacts. Phases are `begin`, `move`, `end` and `cancel`. Each finger keeps an ID from 1 through 10. A mouse uses ID 0. |
| test() | Exercise real app logic with assert. Check, create, update and install run this after both render passes. |
| rect(x,y,w,h,r,color) | Fill a rounded rectangle. |
| circle(x,y,r,color) | Fill a circle. |
| line(x1,y1,x2,y2,width,color) | Draw a line with round caps. |
| text(label,x,y,size,color,weight) | Center a label at the point. The optional weight defaults to 500. |
| save(value) | Persist a UTF-8 string up to 16 KiB. The next launch receives it in state. Saves are disabled during checks. |

Choose one input handler. If both are defined, the runner uses `touch`. Track contacts by ID and drop them on end or cancel. An ID can be reused as soon as that finger lifts. Start network requests only from a tap or an end event. GTK combines redraws between display frames. See [Fingertips](fingertips.lua) for an example that supports multiple simultaneous fingers.

Use 0xRRGGBB colors. Layouts should adapt to available space. The two render passes use 1024 × 670 and 768 × 926. Keep hit targets at least 48 pixels wide. The runtime limits Lua source to 256 KiB, the Lua heap to 8 MiB, and each callback to 1.5 million VM instructions and 4096 drawing operations. Lua can use the bounded HTTP and status helpers above. It has no direct file, process, package, debug or dynamic-loading APIs. The drawing API has no continuous update timer.

## Workstation checks

Use a normal account with GTK 3, Lua 5.4, libcurl and json-c development packages, a C compiler and pkg-config. From the repository root run the following.

    cc -Os -Isdk/touch native/touch.c -o "$HOME/.local/bin/vela-app" $(pkg-config --cflags --libs gtk+-3.0 lua5.4 libcurl json-c fontconfig) -lm
    cd sdk/touch
    vela-app check week
    vela-app install week
    vela-app open week

The ARM build uses scripts/touch-build.sh with the same ARM Alpine image as the browser build and the checksum-pinned Lua source. The app runner embeds the Lua library and distributes its license. The test procedure is in [the verification record](../../VERIFICATION.md).
