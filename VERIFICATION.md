# Vela 1.8.0 on the P105

The release work ran on the original Wi-Fi iPad mini, on the same 8 GiB Cascadia Linux installation, with labwc and the PowerVR SGX543MP2 render node open. Navigation tests used a temporary Linux multi-touch input device on the running iPad. It routes contacts through the kernel, libinput, the compositor and Vela. It cannot judge fingertip comfort or how glass friction feels.

## Scrolling

The timing probe collects Wayland frame callback times in memory. It stores no text, screenshots or input coordinates. The measurements below are ranges of the median spacing on repeated portrait swipes. A smaller interval means more frequent display callbacks. The measurement includes the compositor, so it is not a panel refresh-rate measurement.

| View | Earlier interval | Drag with shared controls | After release |
| --- | --- | --- | --- |
| App Store | No paced callback or glide | 20.5–20.8 ms | 20.4–21.3 ms |
| World Clock | 37.2–38.9 ms | 20.4–21.3 ms | 20.4 ms |
| App Library | 187.8–205.1 ms | 20.4–21.5 ms | 20.4–21.3 ms |
| Notes with the keyboard open | 28.0–29.3 ms | 20.6–21.3 ms | 21.3 ms |
| Task Manager | 33.3–34.1 ms | 21.5–21.6 ms | 20.5–20.9 ms |
| Settings → Services | 29.8–29.9 ms | 20.7–21.5 ms | 21.3 ms |
| Settings → Apps | 21.2–21.3 ms | 20.6–21.0 ms | 21.3 ms |

The Store, Clock and Library checks started at the top, swiped in both directions and added a faster flick. The indicator moved on all nine trials. In a separate six-swipe pass, the interval from the final drag callback to the first glide callback was 20.0–21.5 ms. A fast reverse Library swipe on an earlier build included one 41.4 ms interval. The later repeat had no intervals above 40 ms. Results vary with concurrent work and cold caches. Long Notes trials used generated multi-line text. The initial Notes comparison already had shared input and still rasterized the entire passage.

Task Manager and Services first built their row cache on drag. That produced good steady motion and a slow start. The current renderer prepares visible rows when it first draws the view and drops them on exit or under memory pressure. In two trials, the first Task Manager callback arrived in 25.6 and 27.9 ms, down from 161.6 and 137.5 ms in that intermediate build. The corresponding Services readings fell from 118.3 and 105.4 to 30.0 and 28.6 ms. These timings are from the frame probe start immediately before synthetic input, not a glass-to-display latency measurement. The Apps pane already used cached rows in the earlier comparison.

## Editing

* In a temporary note on the tablet, hold and drag produced 34 magnifier callbacks, with typical moving intervals of about 21 ms. The check counted cursor and handle pixels on the device. Double-tapping selected a word. Dragging a handle extended the selection. Typing replaced it and Undo restored the reference pixels. The stored notes were unchanged.
* The shell test exercises composed and decomposed accents, cursor movement, wrapped selections, long-press timing, scrolling while extending a selection, gesture interruption and selecting in Codex. It compares cached text with a single full layout, including a crossing at a strip boundary. Repeat from the desktop check scripts or the ARM workflow.
* This release adds a shared implementation in the Vela shell and apps using its controls. External GTK, SDL and browser windows retain their own text and scrolling implementations. The tablet’s software keyboard is available to external apps. Password fields never enter the Vela text-selection registry.

* In Search, entering a short query, hiding the keyboard and tapping the field restored the keyboard with the query intact. Both the tap path and the action path are covered. A local mock clipboard verified accented Cut and Paste, Undo, Redo and cancellation of an outstanding paste after moving the caret.
* The keyboard sends only a fixed editing mode alongside the project title in the window metadata. The field value stays out of that channel. The SDK exposes no direct clipboard-read function to Lua.

## App development

The C and Lua tests request 50,000 items, verify a bounded row cache, select a visible row, interrupt a glide and verify that the stopping touch did not open another row. The native Objective-C test exercises both delegate callbacks with the same C control on the development host. The ARM package uses C and Lua without shipping an Objective-C runtime.

The Field Notes sample also ran on the real Wayland seat as the project account. A flick moved the list after lift and left the detail unchanged. A new tap changed the entry. The text menu and lens reacted to synthetic touch input. The keyboard opened, entered a character, dismissed, reopened and entered another. The sample used about 18 MiB of proportional memory on this P105. The temporary project, state and input device were removed after the check. No account inference was needed.

## Installed size

Relative to the previous tablet installation, the launcher, Lua runner, builder instructions and Field Notes example together add about 70 KiB of file contents. Temporary rows and GPU textures consume additional RAM while a view is active. The launcher uses the existing graphics stack. It adds no background service, parallel account or second Codex runtime. The release keeps the compact, full and desktop-only installation choices.

# Vela 1.7.0 on the P105

The original Wi-Fi mini ran the 1.7 desktop on its existing 8 GiB Linux installation and accelerated kernel. The touchscreen reports ten contacts. The repeatable input checks below injected Linux touch events on the iPad through a temporary virtual touchscreen. They test input handling, rendering and the running compositor. Physical finger feel and palm rejection still need human evaluation.

## Gestures on the tablet

* Home grouped Notes and Calculator as Productivity. Moving Notes out dissolved the folder. All 49 existing entries returned to their original cells. The three newly recorded apps included YouTube and Web Lite. No duplicate appeared.
* Double Home and a slow upward swipe both opened recents. A single press returned to the same reader. Flicking its card up closed just that window. The existing minimized player remained open.
* Full-screen Freeform stored 850 samples from ten simultaneous strokes. Undo removed the strokes independently, returning the fixture to an empty board. The Lua runner showed one, four and ten active contacts and released all markers.
* Photos opened a generated 1024 × 768 test pattern. Its central marker measured 64 pixels at fit, 126 inside a nominal 2× crop and 158 after double-tap. A one-finger pan moved it 140 pixels. Pinching inward restored 64 pixels and the original center. Removing the fixture left the existing library entries and metadata unchanged.
* Both camera devices connected and responded to pinch zoom. The check counted the selected control on the iPad, closed both devices and verified that the gallery was unchanged. It did not save or transfer sensor images. The synthetic encoder tests cover quarter-turn rotation and fractional crop with a reusable output surface.

## Motion on the physical display

The timing command samples Wayland callbacks from the actual launcher. The test performed four horizontal Home gestures and six horizontal gestures in recents after opening nine native views. The overview held recent previews and one minimized external video app. The first sideways drag previously had a 63.2 ms gap. Warming the neighboring column during entry brought the largest gap in the first drag down to 24.0 ms in the repeat.

| Phase | Samples | Median interval | 90th percentile |
| --- | ---: | ---: | ---: |
| Home drag | 107 | 21.8 ms | 22.6 ms |
| Home release | 37 | 22.1 ms | 22.5 ms |
| Recents drag | 174 | 21.9 ms | 22.5 ms |
| Recents release | 68 | 22.1 ms | 22.5 ms |

Launcher proportional memory was 19.6 MiB on Home, 25.0 MiB in the preview grid and 22.2 MiB after returning to Home with the previews retained. The timing sampler runs only when requested. Four-finger navigation, horizontal scrolling in both directions and return to the previous app were also exercised through the display server.

Sketch drew ten separate lines and restored the empty canvas after ten Undo operations. The GTK app runner test checked all ten marker positions after moving them simultaneously, then verified release. Both camera indicators changed before the fingers lifted.

## Web Lite

The GTK reader uses the NetSurf 3.11 engine with JavaScript disabled at build time. A generated page of colored article blocks allowed the same on-device test to compare proportional set size across the browser account's processes. These figures include the image helpers. They exclude compositor allocations, driver memory and shared buffers mapped only by other processes.

| ARMv7 client | Approximate PSS with the fixture |
| --- | ---: |
| Stock NetSurf GTK | 36.5 MiB |
| Vela’s WebKitGTK preview | 92.8 MiB |
| Web Lite | 33 MiB |

Public HTTPS checks included an example document, a news listing, a Wikipedia article and the Vela guide. Page content matters. The illustrated article reached approximately 65 MiB. Web Lite was able to return to the same window through Home and to use Vela's touch keyboard. The tests found and fixed a blank-page case involving vertical auto margins. Generated layout checks cover automatic horizontal and vertical margins.

In the original GTK implementation a news listing took roughly 120 ms between redraws while dragging. Using temporary Wayland surfaces brought the median interval between submitted scroll updates to about 17 ms on the same listing. Four controlled drags reproduced the exact same colored boundaries on hold and after release. These figures describe client updates on one tablet. Display refresh and frame presentation can differ. Long or complex pages can still pause during layout. Use LibreWolf for web applications, video and sites requiring JavaScript.

# Vela 1.6.0 on the P105

These checks used one 32 GB Wi-Fi iPad mini 1, iOS 9.3.5 build 13G36 and its existing 8 GiB Cascadia Linux installation. The public desktop package contains no kernel, firmware, boot image or account. The [optional iOS manager](ios-storage/) and [media driver sources](kernel/BUILD.md) are separate.

## Graphics and YouTube

The SGX543MP2 already rendered the desktop under the earlier kernel. The new kernel exposed the separate VXD390 H.264 decoder and M2Scaler. Both cameras remained available to Camera. In a test as the player account, the two camera devices denied access. The video engine and its media controller allowed access. All permissions came back on the next boot.

Two synthetic H.264 clips each decoded all 192 frames. Eight frames per clip, including the last, matched the software reference byte for byte in NV12 at 1280 × 720 and 1920 × 1080. With checksumming removed, the decoder processed approximately 141 and 75 frames per second respectively. Those figures exclude rendering, network and audio. A generated four-shade scaler fixture checked padded 1088-row input, cropping and output pixel values.

The following runs used the physical display and the real player path with a test entry point. It suppressed history writes and muted playback. The figures count new pictures submitted by the client. The iPad has a 1024 × 768 display. The scaler fits landscape HD to a maximum width of 1024 pixels.

| Public H.264 input | Time played | Client pictures | Result |
| --- | ---: | ---: | --- |
| 720p at 24 fps | 12.01 s | 289 | No additional drops or rebuffering |
| 1080p at 24 fps | 24.00 s | 576 | One additional drop, longest gap 71 ms |
| 1080p at 60 fps | 42.01 s | 1,256 | Stayed at 1080p with a 30 fps target. Five additional drops, longest gap 82 ms |

At 48, 50 and 60 fps, VXD can decode all reference pictures while the player forwards alternate frames for display. In two 22-second runs from the same 1080p60 source, the direct path presented 554 pictures in 17.32 CPU seconds. With the scaler it presented 652 pictures in 11.58 CPU seconds. In a subsequent 42-second test the larger HD read-ahead reduced the longest observed gap from 538 to 82 ms. These are short observations on a network connection. The options depend on the formats made available by the video. A software fallback, lower resolution or a pause during a quality change can still occur.

The two media blocks reported suspended after the player closed. Offline automated tests also delivered frames through the asynchronous path, deliberately failed a decoder element and verified continued CPU playback, seeking, pause and end of stream.

## Memory, controls and sound

* The 250 Hz kernel had preemption, both CPU cores, L2 prefetch, a 96 MiB contiguous allocation pool and 256 MiB of LZ4 zram swap. The pool used about 5.6 MiB of RAM for a 16 MiB generated test. All 4,194,304 words were recovered. There was no disk swap.
* The Home and Settings tests each ran eight swipes idle and eight with a CPU core busy. Median display update intervals remained around 20–21 ms across the original and new kernels. This sample does not establish a general scrolling speedup.
* Control Center powered Bluetooth on and off and physically blocked and re-enabled Wi-Fi. Reconnection took about 6.5 seconds with the same address and DNS configuration. The normal launcher and both SSH routes worked after boot.
* Each camera returned six 640 × 480 frames and a valid in-memory JPEG. No camera image was saved. The in-kernel microphone exposed the expected ALSA card. Four seconds of mono input at 24 kHz delivered 192,000 bytes to a byte counter while silence played. The [signed-in Voice test](#voice) was on the earlier kernel.
* Manual display brightness worked and was restored. The optional light sensor driver failed its chip ID read on this tablet, including after wake. Automatic adjustment based on that sensor remains unverified.

## iOS manager and boot

The installed Vela manager retained the original application identifier and a single Home entry. On this device it switched to Accelerated, back to Original and again to Accelerated. Each selection passed the five-file startup check. Verifying both images in the app succeeded. A short tap left iOS active. The long press started the installed kernel and the desktop came up on the 8 GiB root with both iOS volumes read-only. All 171 desktop runtime files matched the expected manifest.

Host tests of the local selector covered 12 interrupted change and recovery combinations plus damaged, linked and incorrectly permissioned files. A previous return from the stock Linux kernel had produced an iOS watchdog restart. The later return from the new kernel had no recorded watchdog fault. Both iOS filesystems passed live read-only verification. The cause of the earlier reset remains unknown.

# Vela 1.5.0 on the P105

The first three changes installed on the physical iPad mini were the launcher, the Voice peer and the native player. All 170 files in the runtime manifest matched. The tests below used the same compositor and the existing account and profiles on Cascadia Linux 6.12. Screen content used to check page dots and switch colors was measured on the tablet.

## Home and Control Center

* On page two, one Home press from Calculator returned to page two. The next press moved the indicator back to the first page with 16 observed display updates. Repeating the sequence with YouTube in its own Wayland window gave 17 updates. The player minimized and its saved library was unchanged. Input used the normal GPIO key handler. The counts include compositor activity.
* The Wi-Fi control disabled the radio and took the link down. It reconnected with the same address and DNS configuration about 6.7 seconds after the second tap. The existing network and a single supplicant were retained. USB SSH stayed available.
* The Bluetooth control powered the adapter on in about 0.45 seconds and off in 0.29 seconds. The tile and the adapter agreed after a quick reversal too. This tests power control. It does not measure accessory pairing or audio routing.

## Voice

The relay moves 20 ms audio frames independently of the drawing loop. When one side stalls, it bounds the queue and drops stale audio. A synthetic check on the iPad resumed after two 1.44-second stalls. A 155-second two-way WebRTC test offered 7,750 frames in each direction. With playback paused deliberately for two intervals totaling 5.5 seconds, the other direction still received 274 frames during those intervals. Both peers shut down normally.

In one signed-in session on the iPad, three short synthetic prompts produced three matching replies including recall of the first answer. There were 1,089 outgoing frames and zero waits for the transport to accept one. A separate six-second microphone check produced 288,000 bytes at 24 kHz mono with silence playing. The account test used synthetic input. These checks do not measure real-room echo, accent recognition or conversational latency for a person.

## HD video

Here are short playback samples with the compact software decoder, the installed SGX renderer and audio muted. The test build counted submissions through the real player on the portrait display. It skipped history writes. Video frames submitted and panel refreshes are different measurements.

| H.264 source | Playback position | Frames submitted | Observed result |
| --- | ---: | ---: | --- |
| 1280 × 720 at 24 fps | 10.01 s | 239 | Two dropped frames, no buffering after startup |
| 1920 × 1080 at 24 fps | 14.04 s | 279 | 55 dropped frames, no buffering after startup |
| 1920 × 1080 at 60 fps | 14.02 s | 278 across sizes | Switched to 720p at 6.74 s with a gap of about 3.1 s |

Auto favors up to 720p for regular frame rates. The menu lists compatible available streams. A higher resolution can cost smoothness on this CPU, especially for 60 fps video. See the [quality menu](docs/images/quality.png).

# Vela 1.4.2

The installer manifest differs from 1.4.1 in one file, the native YouTube player. The ARMv7 executable grew by 940 bytes. The other 169 installed files, including the Codex executable, have the same digests.

The host and Cortex-A9 builds passed the player tests at both tablet orientations in light and dark mode. A separate Mesa OpenGL ES 2 run exercised the accelerated blend path on the host. With synthetic content the checks sampled the background under the toolbar fade, tested eight small scroll steps without repainting a cached row, rejected taps on hidden items and verified that a solid video frame stayed visible as the list scrolled behind it. These are rendering tests. The physical scroll timings below are from the preceding 1.4.1 build.

The optional [Cascadia storage tools](ios-storage/) include a read-only host check that uses the Linux address translator. A 4 GiB to 8 GiB plan preserved 6,692,864 logical block addresses and reassigned 1,048,576 blocks in 128 chunks. The checker rejected an 8 GiB plan calculated from the wrong starting size and accepted a fresh plan from an intermediate allocation. The Linux installer never applies this plan or edits a partition table.

# Vela 1.4.1 on the P105

These checks used the installed programs and the existing labwc session on the physical Wi-Fi iPad mini. Input came from a Wayland virtual pointer on the built-in 768 × 1024 display. Timings include the test controller and polling interval. They are single observations, with different file and graphics cache conditions.

## Navigation and responsiveness

* The running compositor and SSH service retained their process IDs. The display woke through the normal button service, the unlock legend changed between samples, and dragging the slider opened Home. A left-edge drag switched between Calculator and Task Manager in both directions. The slow bottom gesture produced the same switcher header as the Home double-press command.
* In Settings the sidebar moved, Services opened from the scrolled list, and its Task Manager shortcut returned to the live process monitor. The previous-app gesture alternated between the two. No service switch was changed during this check.
* A game save showed that even the tiny button daemon could lose its program pages to reclamation. The static button service now retains its current mappings. Vela and the lock use on-fault retention on selected read-only program and Wayland library pages. One measurement after interactive tests showed 1,364 KiB of system-wide locked memory. The lock watches its visual settings for file changes instead of reading them at every wake.
* A mobile keyboard and an app have different coordinate systems. Both touch and pointer routes now treat the keyboard’s own bottom edge as the start of a system gesture. The left edge also stays available above it.

* The physical Home path received timed key events 230 ms apart through the existing button input device. A small on-device pixel comparison identified Calculator after the first release, then the switcher after the second press. Home in the switcher returned to Calculator. Another single press kept the current app until the 340 ms deadline, then the dock matched a deliberate Home request. The top Home control passed its double-tap check. The pressure strip opened the same Task Manager header as a direct launch. No physical-display image was exported by these checks.
* On a test compositor the same dismissal restored a separate Wayland terminal. Host and ARM tests also cover finding the origin after reordering, retaining the selected calendar day and the scrolled Settings pane, closing the origin first, and reaching final entries in two model columns, Photos, Search and App Library. Portrait, landscape, light and dark runs passed. The 60 Hz [illustration](docs/Switcher.mp4) uses the renderer with synthetic data. It does not measure panel frame rate.

## Home launches

| Entry | Page on this tablet | Approximate time to a window | Result |
| --- | ---: | ---: | --- |
| SuperTux | 3 | 16.7 s | Screenpad started, then released its controls at Home. The game paused, resumed for closure and exited after saving. |
| Neverball | 3 | 3.2 s | Opened, paused in the background and closed from the switcher. |
| Numpty Physics | 1 | 2.0 s | Opened, paused in the background and closed from the switcher. |
| Screenpad | 3 | 10.9 s | The editor opened. A flick in the switcher closed it and its interpreter exited. |

These were launch and lifecycle checks. Gameplay, sound quality and physical touch mapping still need hands-on testing. The original SuperTux launch tried X11. The supported games now request SDL’s Wayland driver explicitly. SuperTux reached a low point of 90,176 KiB available in the test. The two launchers share a single instance and the memory check now reserves room for startup. Close a paused game before starting a large application.

## Camera and Browser

The Camera test opened the real lens without taking a picture. The video device was open within 0.25 seconds of the request. Tapping the latest thumbnail released it within 0.33 seconds. Tapping Camera at the top of Photos reopened the same device within 0.42 seconds. Returning Home closed the device. These times describe device ownership, not the first displayed frame. The test collected no camera media or gallery images.

The first test on the physical display revealed an extra compositor title bar and a missed gesture above the browser keyboard. After correction the address bar worked directly below the status bar. Reopening a running browser reused its window. Both edge gestures and a flick to close passed. The full browser process tree exited. The touch window took about 8–20 seconds to open in the observed runs.

Vela’s page input handler accepts only a fixed keyboard mode for the active HTTPS web frame. On the [public Selenium form](https://www.selenium.dev/selenium/web/web-form.html), the normal field showed a key preview. Holding the same key in the password field suppressed it. The text area, focus loss and disabled field behaved as expected. No form was submitted. The status bar still offers a manual keyboard for custom controls.

The optional LibreWolf engine ran from its installed read-only image. Four cold-start trials with direct loop I/O averaged about 17.5 seconds versus 20.1 seconds with the earlier mount. Site complexity, file cache and flash reclamation affect this significantly. The first request after installation can be much slower.

## YouTube player

The independent [player](opaline/) is about 1.5 MiB on ARM. A real Home session opened its window in about 1.9 seconds. A touch test verified thumbnails, entered a public video identifier through the system keyboard and observed the ALSA playback endpoint about 1.9 seconds after submission. Four timed samples of a small area of video produced four distinct fingerprints. Speakers were muted during the automated check and restored. Entering the switcher closed audio. Pressing Home returned to the same process. After a history save, flicking its card closed the app in under one second. A pending flash operation can delay exit. A separate workstation test played past a 90-second seek with both public streams.

Six matching vertical pointer swipes were delivered through the same compositor. Each sample counted display updates for 1.47 seconds using the SGX display counter. The update intervals include the compositor and pointer, so these are approximate whole-screen measurements. All trials started after real thumbnails appeared. The final version caches a few rendered rows and uses source rectangles to scroll them.

| P105 result | Redraw entire view | Cached row trial | Installed check |
|---|---:|---:|---:|
| Range of per-swipe 90th percentile intervals | 136–187 ms | 25 ms | 25–26 ms |
| Total player CPU ticks | 659 | 74 | 81 |
| Last anonymous footprint | 23,212 KiB | 19,528 KiB | 19,572 KiB |

## Codex startup

On the actual account the previous model request twice timed out at around one minute while Codex was waiting for directory and legacy diagnostic log writes. The saved-list path used the existing CLI catalog and showed Apply within 0.71 seconds of the test request, without an app-server process. Cancel preserved the configuration. The test did not send a chat. Cached choices are provisional and checked against the server before a text request. If the catalog is absent, or when the user selects Refresh, the client requests the live model list.

A retired server that is still waiting for storage is reaped before starting a new one. The keyboard, tab, privacy, app ownership and serialization tests run in the desktop and ARM test suites.

The signed-in ARM server returned 12 visible models with 71 supported reasoning choices across them. On the installed picker, Apply appeared in 0.75 seconds, a drag scrolled the list, and Refresh used a single process and returned in 1.60 seconds including UI settling. The unmodified account, project and settings locations were retained.

On the tablet the ARM WebRTC helper negotiated an Opus track with the signed-in account. A synthetic spoken prompt asked for a single fixed word. The remote transcript matched exactly and the reply contained active audio. Peak anonymous CLI memory was 7,204 KiB with 300,144 KiB or more available. A separate on-screen dictation tap opened the real microphone, and Home released it without a transcription request. This does not assess human conversation quality, acoustic echo or every account tier.

With a stale catalog, temporary conversation creation took 22.71 seconds and two catalog writes hit the flash queue. The Vela voice launch now uses the same on-device text catalog if present, disables shell snapshots and keeps empty temporary CLI helper directories on a small RAM mount. The same pre-audio step took 0.48 seconds with no traced flash writes and 0.49 seconds on the final installation. Those are warm, pre-connection timings. Model Refresh and resumed sessions use the ordinary discovery route.

## System and storage

Both read-only mounts reported direct I/O. The 94.14 MiB compressed Codex image reproduced the exact 237,242,848-byte ARM executable. The installed desktop, programs and supporting files were verified individually. On the P105 the live driver identified PowerVR SGX543MP2 with Mesa 26.1.8, OpenGL 2.1 and OpenGL ES 2.0. It exposed zero vertex texture units. The launcher and native player both used graphics device descriptors.

Small writes can still stall the underlying 32 GB NAND driver. Live logs showed repeated single-block reclamation with roughly 3,674 active logical blocks and a 312-block context about every 5.25 seconds. Earlier and later observations show varying densities. The desktop installer neither replaces this driver nor repartitions the tablet. Keep power connected until the install finishes. The custom third-party desktop is independent of Apple, Google and OpenAI.

# Vela 1.4.0 on the P105

Checked on 14 December 2026 on an original Wi-Fi iPad mini running Cascadia Alpine ARM hard-float with the PowerVR SGX543MP2 renderer. The tablet had about 469 MiB usable RAM and no swap. The live update preserved the running compositor and SSH session. It changed user space only. The browser is an optional install.

## Desktop

* The running launcher, button service and resident lock matched the installed binaries. The button service owned the hardware input descriptor. With the panel off the lock reported ready, stayed in poll and consumed no additional CPU ticks over a 23-second interval. Test images verified a moving highlight, the static reduced-motion and dark-panel cases, a bare initial Home frame and the delayed entry of icons and dock.
* In a private labwc session, virtual pointer gestures switched both ways between native views and between a native view and a separate terminal. An upward drag with a hold opened the switcher over both. The top reservation stayed constant across simulated locking and rotation, and Camera occupied the full 1024 × 768 surface. These are compositor tests, not physical finger or button timing measurements.
* A read-only check on the tablet found 50 positions in use across three pages including four widgets. Both orientations had zero overlaps, out-of-bounds tiles or missing eligible programs. The Store found the installed SuperTux, Neverball, Screenpad and Numpty Physics launchers. This checks their registration. It is not a gameplay benchmark.
* On the device the navigation harness exercised removal, restoration, scoped App Store search, unsaved draft retention, alternating apps, slow upward swipes, card dismissal, cancellation and Close All. A separate test froze and resumed one of its own children while an independent client continued running. Only the known game children are automatically paused.

A pair of live snapshots of the launcher, its supervisor, button and lock services, orientation and idle watchers, and the old desktop extras measured **48.4 MiB before and 27.3 MiB after** by proportional set size. Including labwc, the totals were **64.6 and 41.0 MiB**. These are selected processes from two points in time. Kernel and graphics allocations, reclaimable pages and application workloads vary. The old extras were two Waybars, the OSD feed, wallpaper and hidden keyboard. Vela now draws the bar, indicators and wallpaper. The legacy keyboard is available on demand.

## Task Manager and Services

Live sampling uses /proc and starts only when the monitor or service list is visible. CPU and resident memory are per process. Disk and network rates are system totals. This kernel reports active flash counters on ftl0p2 and zeroes on the parent device. No counter is inferred from elapsed time alone.

The physical tablet passed process sampling, stale-identity rejection and pause, resume and end on an isolated child. The service test activated just the hidden app keyboard and returned it to its original off state. SSH and Wi-Fi controls were rejected as intended. The registry contains 33 service roles, discovers other resident system children and offers switches for six supported helpers. Other roles are read-only. Service changes last for the current session. The other five switches were not exercised on the live system.

## Media

The recorder keeps a bounded, sealed memory file until durable publication. The album can read a completed clip independently of the storage worker. Forcing the worker to wait at fdatasync on the iPad, opening the synthetic full-size clip took **19 ms** and the still **17 ms** in one run. The test checked Camera return, mode and zoom retention, unobstructed viewing, matching audio bytes, Home and retry after an injected I/O failure. This is time to make decoded media available in memory. It does not measure the duration of a physical flash write.

The host and Cortex-A9 suites checked JPEG orientation, video playback, old silent files, favorites, move and restore. Independent decoders verified four-second synthetic landscape and portrait tracks at 15 and 30 fps with 60 or 120 frames and 96,000 PCM samples per clip, including a simulated preview stall. The earlier physical camera and microphone checks are recorded below. Capture is still limited to 640 × 480, 60 seconds or 28 MiB. A pending capture is volatile until the save finishes.

## Codex

A fresh, disposable account directory on the P105 ran the installed ARM CLI against a loopback test provider with artificial 24 kHz audio. The test changed the model and reasoning level, checked the open-app action, restored a conversation and wrote a file in an isolated project. Voice received the transcript, handed off a device action, returned all 4,800 sample bytes and stopped on simulated lock. A 24-second session handled 239 packets. No live provider or real microphone was involved in these tests.

In an A/B run, the optional plugin catalog synchronization thread grew rapidly. With it enabled the CLI reached 77,112 KiB of anonymous resident memory in 3.78 seconds and the guard stopped the test. With it disabled the CLI used 9,720 KiB of anonymous memory at 24 seconds, plus about 100,500 KiB of mapped file pages. Vela passes a per-process override to the app server. It does not rewrite account settings. Startup took under a second with a warm file cache. A cold launch is slower.

## LibreWolf on the tablet

The engine ran first with read-only temporary storage and the tablet’s RAM cache. The permanent ARMv7 LibreWolf 160.0 image then passed a complete SHA-256 readback. This 139.7 MiB image took about 42 minutes to install on this tablet. It stays mounted read-only after the browser closes. The optional App Store installer assembles from individual pinned Alpine packages. Its separate archive assembly test checked the executable, libxul and ARM version output.

A private headless labwc session on the P105 exercised the installed engine, packaged touch interface, virtual touch input and a temporary profile. On the final pass, the window appeared after 11 seconds. The on-screen keyboard entered an address, Return dismissed it and a live HTTPS page rendered in landscape and portrait. Available system memory stayed at or above 173 MiB during that pass. Repeated runs also tested tab switching, history, favorites, zoom and Find on Page, including moving between two matches. The touch window launched a separate desktop browser on request. An earlier full desktop cold launch took about 142 seconds to show the test page and longer to interact. These are individual observations with different cache conditions. Add-on installation, downloads, all sites and all writing systems were not tested. Missing system fonts can leave some glyphs blank.

The touch interface keeps one active remote content page. Switching tabs restores addresses and can discard unsent text. Its session history ends when the window closes. Favorites are checkpointed on clean exit. The desktop profile is separate, and persistence of arbitrary browser sessions and extensions across a reboot is outside this preview.

## Known constraints

The 32 GB flash translation layer can spend several seconds reclaiming a block even for small updates. That can also stall reads. Vela defers capture, layout, drawing and appearance saves, limits simultaneous work and checks available memory during Codex requests. Applications can still encounter stalls, especially during installation. There was no kernel replacement, cold-boot test, end-to-end live-account voice call or claim of iPadOS compatibility.

# Vela 1.3.1 performance checks

On 14 December 2026 the P105 ran an offscreen EGL test on the actual PowerVR SGX543MP2. It used a generated image, a test tone and a new empty profile. No window, account or physical microphone was needed for these checks.

* Changing the launcher’s own Mesa texture layout removed a redundant padded texture copy. In a synthetic, unpaced test the full video upload and controls path rose from 19.83 to 57.08 frames per second. This is processing capacity. The physical cameras supply up to about 30 frames per second. The static Home rendering was byte-identical, and a high-contrast camera scaling pattern produced the same interpolation results. The launcher drops its automatic driver override for other GUI applications.
* Small Freeform stroke updates on that offscreen surface took 2.31 ms median with a 2.37 ms 95th percentile in this run. The first full upload took about 55 ms. These timings exclude physical touch delivery and display scanout.
* The 15 fps format and gain control remain compatible with the original 1.3 clips. The 30 fps option was checked with synthetic input on the iPad, including a deliberate 220 ms stall. Two four-second, 120-frame clips produced picture transitions one frame after the test tone changes in both orientations while the GPU preview was running. The 15 fps run produced 60 frames with the transitions at the matching frames. Frames may repeat if the camera or encoder cannot keep up. Old silent AVI playback, error handling and both unboosted PCM rates were tested separately.
* On a workstation, <code>tests/film.sh</code> independently decodes both rates and both orientations with FFmpeg. Each four-second soundtrack contained 96,000 samples. <code>tests/drawing.sh</code> also checks buffered settings, newer edits during a blocked save and the separate handling of sensitive settings.

# Vela 1.3.0 verification

Tested on 14 December 2026 on an original Wi-Fi iPad mini P105 running Cascadia Linux, and on a workstation with a private Wayland compositor and a separate ARMv7 userspace. This release changes userspace only. The system update leaves the existing kernel, partitions, firmware and account data alone.

## Camera and media

| On-device measurement | Rear | Front |
| --- | ---: | ---: |
| Sensor frames delivered per second with automatic low-light exposure | 15.44 | 17.20 |
| Sensor frames delivered per second with the faster preview setting | 29.76 | 29.72 |
| First frame in the faster run | 440 ms | 432 ms |
| Average read and conversion in the faster run | 5.46 ms | 5.55 ms |
| Decoded video frames in a three-second clip | 45 | 45 |
| Decoded mono PCM samples at 24 kHz | 72,000 | 72,000 |
| Clipped samples | 0 | 0 |

Both lenses used the actual ISP, full-range YUYV, four memory-mapped buffers, the camera recording worker and the P105 microphone. These short tests ran in temporary RAM storage. The rates measure sensor delivery during recording. They do not measure display presentation or guarantee flash save times. All camera files stayed on the tablet and were removed immediately. No microphone recording or physical camera image is included in the project. The recording clock is 15 fps. Low Power Mode and Auto FPS allow a lower sensor rate to accommodate dim conditions. The optional gain stage applies one factor to the whole clip, capped at 4×, leaving high peaks unchanged.

* A separate Cortex-A9 microbenchmark of 120 identical-size synthetic frames measured 9.17 ms median for the preceding scalar converter and 4.06 ms for the NEON version. The UI now retains the control layer and uploads the camera image separately.
* Run <code>tests/film.sh</code> after a host build. Two four-second synthetic clips included a deliberate 220 ms preview stall. Independent FFmpeg and ffprobe checks found 60 JPEG frames, 96,000 PCM samples and corresponding picture and tone changes in both orientations. The ARM media test also verified unchanged unboosted samples at the player’s input.
* <code>tests/camera-stream.sh</code> uses a simulated V4L2 queue. It covers frame selection, buffer returns, cancellation while the driver is starting, switching lenses during shutdown and leaving a covered camera.

## Responsiveness and storage

* <code>tests/drawing.sh</code> holds a write open and checks that later strokes, board switches, undo, redo, clear and reopening preserve the newest data. The P105 processed 250 additional synthetic two-point strokes and pen lifts in about 37 ms total with the write held. This excludes physical input, painting on the panel and NAND service time.
* In an isolated Wayland run with Mesa, two long strokes generated 127 small texture updates covering 42,530 pixels, plus four full uploads including entry and reopening. A pixel comparison of the ink area before and after reopening found no difference. Key previews worked in Search, Notes and a separate Linux terminal. The touch tests cover both orientations, disabled previews, cancellation, Shift, Portuguese alternates and Wi-Fi password suppression.
* This 32 GB tablet’s flash translation layer can spend roughly 4.8 seconds reclaiming one block, holding up other disk activity. The live update encountered this behavior. The desktop uses background saves and batches visual settings, strokes and personal-app state. It cannot eliminate kernel-level stalls. Wait for a video save confirmation before shutdown. The update installer can omit the CLI and verifies the installed copy first.

## Codex and connected apps

* The physical tablet ran a real project-user shell write through the installed ARM app-server with a local scripted response, fresh temporary home and no personal sign-in. The direct self-test also used <code>command/exec</code>. The build defaults to a workspace sandbox. Direct access is a per-device, owner-selected setting. No personal preference file is part of the release.
* The ARM and workstation suites check mode changes on resumed conversations, device tools, model and effort selection, chat history and synthetic realtime audio. The earlier authenticated text check is recorded below. Live account voice remains unverified.
* The physical tablet ran the touch runtime’s device-status and loopback HTTP/JSON tests, including invalid text, oversized responses and redirect rejection. Vitals passed icon, layout and app checks in light and dark modes and was installed under the project user.

# Vela 1.2 preview verification

Recorded on 13–14 December 2026 with a first-generation Wi-Fi iPad mini, the P105 Cascadia ARMv7 image, a separate ARM emulator and a Linux development host. The 1.1.0 release remains pinned to its original digest.

## Hardware

* The launcher, lock, touch runner, browser, Settings artwork and Linux integration were updated on the iPad. The live launcher and lock executable matched their installed files. All 74 files in the update were verified against the final manifest. The compositor, input daemon and Waybar processes were preserved. The original system files have local recovery snapshots. This was an in-session update with no firmware, partition or kernel replacement.
* Physical Home captures showed the installed Linux games, personal app and new navigation strip. The saved user arrangement survived replacement of the launcher. The on-device catalog tests covered hidden entries, the touch game preference, retained alternatives, projects, multiple sheets, dock swaps, compact widgets, full widgets, order migration and newest-save persistence.
* Both native cameras returned six 640 × 480 YUYV frames and encoded a valid JPEG each. The test consumed the samples in volatile memory on the iPad. No personal photos were exported. The final media test used synthetic imagery on the tablet and in emulation. The workstation also decoded both ten-frame Motion JPEG test clips. The separate synthetic memo test checked sample identity and stopping on lock. No microphone audio from the user was used in the test.
* The account’s local ARM app server accepted model/list, returned twelve visible models and supported efforts, and completed one separately authorized ephemeral fixed-word request. This checks inference on the device. In a separate loopback test the touch client selected a model and effort and the Responses fixture received both. The ARM server also restored recent text, invoked the device tool and completed a synthetic live-voice handoff. No further paid prompts were used.
* The installed kernel lacks user and network namespaces. Running mini-check confirmed that bubblewrap could not create the workspace sandbox. Local Vela app building remains available as a separate path. The sandbox was not disabled.

## Performance

The device reported about 469 MiB usable memory. In a five-second visible idle sample, Home added zero CPU ticks. Launcher proportional memory was about 22.5 MiB, with no process swap. The shell executable is approximately 542 KiB. The separate CLI can be much larger while working. One resident-set sample was about 204 MiB for Codex alone.

With a 47-item, three-page catalog, a benchmark on the P105 measured 0–1 ms of CPU preparation for cached page changes and edit-mode entry or exit. The previous implementation repeatedly rebuilt its artwork and took roughly 270–500 ms. Drawing General once took about 77–81 ms after typography changes and 17 ms on a warm repeat. A separate headless Wayland session exercised the GLES path using Mesa, including a sidebar flick, a tap on the new row, the widget gallery, paging and rotation. These measurements exclude physical input latency, display presentation and the cost of an overloaded storage device.

The installed 32 GB flash driver repeatedly moved a single superblock for small writes during deployment. Disk writes sometimes stalled for seconds despite free ext4 space. The update was completed, the queue drained, and the running desktop was checked again. Avoid bulk reinstalls on a device showing this symptom. A proposed storage change was tested separately in memory and is not part of Vela or its installer.

## Reproduction

Run the build instructions in [the native desktop directory](devices/a5/tools/desktop/mini/README.md). Both check.sh and arm-test.sh include the basic, lock, motion, touch, surface, media and app-view programs. Use isolated profiles for every test. The physical preflight ran the seven programs with synthetic or local test state. The integrated touch tests include both orientations, network selection, editor bounds, the Settings sidebar, automatic appearance changes, ordered writes, interruption, stale model handling and scoped searches.

The host and Cortex-A9 suites passed. Additional checks included tests/apps.sh, tests/local-media.sh with fake record and playback commands, tests/player.sh, tests/roundtrip.cjs with the ARM executable, two-theme SDK installation and update checks, and the SDK’s native counter export. A live forecast query for a public test city was saved and loaded again from a temporary profile. The website was checked at four widths and its local links and assets were resolved. The generated guide contained 39 pages. The newer screenshots use synthetic profiles and a test-image camera feed.

This revision does not establish a cold-boot result, physical touch-to-display timing, successful pairing of every accessory, live account voice or support for every external program. It provides native Linux equivalents for supported workflows. Apple services, iOS packages and the Apple developer frameworks are unavailable.

# Vela 1.1.0 verification record

The release targets the original P105 Wi-Fi model. Tests used disposable profiles, ARMv7 Alpine userspace under QEMU, a headless labwc compositor and a separate ARM VM for Codex sandbox checks. No live OpenAI credentials, user projects or real power data were used.

| Area | Observed result |
| --- | --- |
| Shell, portrait and landscape | Host and Cortex-A9 ARM suites passed hit testing, editor bounds, Unicode save and deletion, calculator arithmetic and errors, timer settings, six installs, launches and confirmed removals. |
| Lock | Cancelled drags, successful unlock, charging schedule, deadline, retry after a failed blank request and screen-off sleep passed. |
| Tools | Host and ARM passed distance, temperature, swap, signed values, weight, drawing bounds, 10,000 points, undo, clear and all four Focus durations including pause, resume and expiration. |
| Games | Host and ARM passed 50 shuffles of Pairs, 999 solvable Glow boards and Trio solo, win, draw and restart checks. |
| Store | The ARM HTTPS client fetched all six modules with the embedded digests. It rejected a one-byte mutation in every module. |
| Admin skills | The ARM app server reported all four Vela skills enabled under admin scope. A local Responses fixture saw the iPad tools and skill names. Each skill passed the skill format validator. |
| Touch chat | The real C client drove the ARM app server through a local Responses service. A scripted tool call installed Week, listed apps and opened Calculator. After a history lookup and resume it read Week and installed a new heading. Both the saved Lua and the installed package matched the expected source. The test used prepared Lua code. An additional run launched the [updated Week window](docs/images/week-update.png) via the device tool on a private ARM labwc desktop and verified a saved tap. |
| App builder | ARM tests checked template loading, icons, both orientations, creation, conflicts, failure preservation, reading and reinstalling. Count and Week ran as separate apps under headless labwc. Input changed their saved state. The Week screenshots show the running ARM app. |
| Device access | A disposable ARM environment exercised a foreground root approval for an identity check, denial, expiration and cancellation on lock. The settings helper changed both timers, double tap, reduced motion and dimming. Brightness used a temporary file in place of a backlight. These tests make no claim about physical power behavior. |
| Live voice | The app server exchanged 4,800 bytes of synthetic PCM, a transcript and a background agent request with a loopback WebSocket. The request reached the device status tool. The test verified microphone mute and lock teardown separately. The ARM ALSA utilities recorded and played 24 kHz mono samples against a virtual 48 kHz stereo device. |
| Dictation | ARM arecord produced an eight-second 16 kHz WAV with 256,044 bytes. Host and ARM checked transcript decoding, failure responses and size limits. A signed-out attempt failed closed. |
| Workspace | In a 512 MiB ARM guest with a Debian test kernel, no swap and no network interface, both the CLI and touch chat wrote a project file. The guest read its contents and verified read-only and parent-directory denials. The touch client restored the conversation and Codex exited. See the [touch client log](tests/workspace-vm.txt) and [CLI transcript](devices/a5/tools/desktop/mini/port/vm/verified.txt). |
| Installer | The SSH installer used a disposable ARM OpenSSH guest, checked the manifest, opened the CLI and rendered Calculator. Installation verified a local counter under the project user and restored the original labwc autostart on rollback. The installer tests substitute a board identifier because Docker supplies no P105 device tree. |
| Site | Five pages rendered at widths 390, 768, 1024 and 1360. Store filters and expandable instructions passed. The updated PDF was rendered and checked across 22 pages. |

From a clean SDK extraction, the host runner built against Lua 5.4.9 and GTK 3, rendered the 80 × 80 icons and two layout previews, installed Count and Week and read both sources back intact.

The Vela shell executable is about 217 KiB and the Lua app runner about 170 KiB. The separately launched, statically linked Codex CLI is 226.3 MiB on disk (237,242,848 bytes). These sizes exclude shared libraries and artwork. The desktop package includes neither a replacement kernel nor the optional V8 Code Mode helper. Run **Codex → Account → Setup → Test workspace** on the installed system before relying on sandboxed commands. A kernel without user namespaces can still use the dedicated app builder. See the [kernel build record](kernel/BUILD.md).

The [GitHub Actions build](https://github.com/sabino/vela/actions/runs/49068591278) cross-compiled Codex 0.177.4 in 34 minutes and 15 seconds from [the ARM patch](https://github.com/sabino/vela/blob/4c29db1f650ddbee80752f58b94bf507598a1460/devices/a5/tools/desktop/mini/port/armv7.patch). The binary reported its version under Cortex-A9 emulation and passed the C client, local voice and touch app tests on the hosted runner. Its SHA-256 is `ee9a01abce169c2d2fea2fc61776de464f9f966a2d8f31cb0af80e6b59ae8813`. This digest covers only the CLI. Use [SHA256SUMS](docs/SHA256SUMS) for the installer archive.

The touch test sampled resident memory every half-second. The largest sample for one Codex process was 121,516 KiB (118.7 MiB). This includes shared pages. Concurrent processes can use more memory. Physical tablet measurements remain pending. The guest kept its root filesystem in RAM. The QEMU translation cache on the host was capped at 64 MiB for both guest tests.

## Earlier 1.0.1 checks

The native SDK generated a counter and replayed three taps. Its desktop player handled rotation, screenshot export and exit. The keyboard passed rapid toggles and used 220 pixels in landscape and 300 in portrait. An ARM WebKit process opened the published store, selected Games and followed redirects to the OpenAI sign-in form. That emulation container used 466 MiB during the check. No credentials were entered. The separate Mesa overlay was source-tested only.

## Run the tests

### GitHub Actions

The [ARMv7 workflow](https://github.com/sabino/vela/actions/workflows/arm.yml) uses a fresh standard Ubuntu runner and builds an Alpine ARMv7 sysroot from public packages. It needs no tablet files or user credentials. Select **Run workflow** and choose one of the following options.

| Option | Additional checks |
| --- | --- |
| **skip** | Run only the desktop, lock screen, apps, device controls and audio checks used on pushes and pull requests. |
| **release** | Verify the release archive and its manifest, then run the included CLI with the C client, a local Responses fixture and synthetic voice. Publishing a release triggers this automatically. |
| **rebuild** | Build the pinned upstream Codex source with the ARM patch, run the same client tests and keep the CLI, licenses and checksum as a workflow artifact for two days. |

Both Codex options also boot a 512 MiB ARM guest with no network interface and check that the sandbox permits a project write while blocking a write outside the project. The workflow has read-only repository access. It does not publish releases or install anything on an iPad.

### Local checks

Follow the [build notes](devices/a5/tools/desktop/mini/README.md) first. For the following commands, set CROSS and ARM_RUN to absolute paths and CASCADIA_ROOT to a trusted extracted P105 desktop root. The assistant, integration and audio tests use ARM binfmt and an Alpine ARMv7 test image tagged vela-arm-test:local with the dependencies in scripts/Dockerfile. Run as a developer account. The offline skills test uses host bubblewrap, QEMU user mode and Python 3. The round trip uses Node with the ws package, host build dependencies and the generated Wayland protocol sources. The loopback services run with isolated test credentials.

```sh
tests/apps.sh
tests/player.sh
tests/integration.sh
tests/audio.sh
tests/assistant.sh
python3 devices/a5/tools/desktop/mini/port/smoke.py devices/a5/build/mini/arm/codex
node tests/roundtrip.cjs devices/a5/build/mini/arm/codex --arm
python3 tests/test-desktop-session.py --root "$CASCADIA_ROOT"
python3 scripts/catalog.py
python3 docs/install.py --verify-only
```

For the optional window check, set VELA_TEST_SEAT to the absolute runtime directory of a disposable headless labwc compositor with a wayland-0 socket and run tests/assistant.sh. Use a private test compositor only. Tap a day after the updated Week window opens. The script checks the saved state before it disposes of the guest.

The full-system test requires the checked netboot inputs from the port directory. Build the image from the port/vm Dockerfile as vela-virt:local and run tests/workspace-vm.sh with the directory containing the two checked VM files. Both tests require host cpio, gzip and split. The guest switches from initramfs to a writable tmpfs root for bubblewrap. It copies the executable in chunks so that it fits in the original 512 MiB memory budget. The root filesystem occupies guest memory and differs from a physical NAND installation.

The ARM test for the public HTTPS catalog uses the generated protocol sources and embedded release hashes.

```bash
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
"$CROSS" -Os -I"$b" -I"$m" tests/fetch.c "$b"/{layer-shell,xdg-shell,foreign}.c -o "$b/fetch"
"$ARM_RUN" "$b/fetch"
```

## Physical iPad mini

On 13 December 2026 the verified 1.1.0 archive passed installer preflight and installation on a Wi-Fi P105 running Cascadia ARMv7 with 469 MiB of usable RAM. The existing labwc, Waybar, Wi-Fi and button processes continued running during the motion update. A wake and subsequent timed screen blank worked. All six pinned packages rendered on the device. Week passed its local app validation. The launcher and lock binaries from the current source supersede those two files in the installed release.

Codex CLI 0.177.4 started as the unprivileged user. An app-server session initialized, listed the four skills and opened a temporary thread. WebKit launched. The local kernel lacks namespaces for the standard workspace sandbox, so the shell check failed and the sandbox was kept enabled. The [separate microphone test](kernel/p105-live/) verified real playback and capture. Authenticated model responses, live voice and transcription remain untested.

### Motion timings

The P105 reported a 768 × 1024 panel at 60 Hz with a 768 × 984 work area. EGL reported PowerVR SGX543MP2, OpenGL ES 2.0 and Cascadia Mesa 26.1.8. On-device previews timed the client’s calls to commit or swap while each effect was active. Idle gaps were excluded. This counts client updates and cannot establish scanout cadence, touch latency or power draw.

| Preview in portrait | Mean interval |
| --- | ---: |
| Initial shared-memory build, all effects | 67.5 ms |
| GPU build, all effects including rate-limited wiggle | 23.8 ms |
| Home entrance | 19.7 ms |
| Page movement in either direction | 19.0–19.2 ms |
| Calendar opening and closing | 19.3–19.4 ms |
| Month changes | 18.7–18.8 ms |
| Stationary editing | 32.2 ms |

This complete 198-interval GPU run preceded the final texture replacement and demo drag changes. The final build also passed the host, QEMU Cortex-A9 and physical ARM gesture tests. An interrupted preview returned control. In a 140-second sample after deployment, the final client measured about 19 MiB proportional memory, 27.6 MiB resident, and 9.5 MiB private dirty after interaction. Across two clock updates the private dirty figure went from 9,692 to 9,704 KiB. CPU ticks did not advance over a quiet 20-second interval. These figures exclude separate applications and do not account for every GPU allocation.

The playback clip is a deterministic rendering of the Settings tour at 50 samples per second, with a sample clock and battery. The native test source is [tests/motion-film.c](tests/motion-film.c). The [gesture suite](devices/a5/tools/desktop/mini/motion-test.c) covers cancellations, cross-page and dock swaps, persistent ordering, lock interruption, reduced motion and both orientations.

### Search, Control Center, connections and keyboard

On 13 December 2026 (local time) the touch preview ran on the same P105. Only the launcher needed a restart for the artwork update. The session retained its labwc, Waybar, button, lock and Wi-Fi processes. Vela reported PowerVR SGX543MP2 for Home. The overlays use Wayland subsurfaces. The public [guide](https://sabino.pro/vela/guide.html#search) uses the native renderer and sample data for the new pages.

* [Touch tests](devices/a5/tools/desktop/mini/touch-test.c) exercised both orientations on the host, QEMU Cortex-A9 and the tablet. They cover short and cancelled gestures, local calculations and settings, symbol flicks, Portuguese accents, undo, redo, filtering, selection during a scan and after a reorder, password cancellation at lock, hit targets and idle deadlines. The SDK player passed rotation, save and exit.
* A separate headless Wayland session tested pulling down on Home, typing and stopping a top-edge drag halfway. A focused terminal received text through the virtual keyboard. On the physical tablet the launcher opened Search and Control Center, then returned Home. These checks used software input and the same native handlers. They do not measure the digitizer or confirm how a physical swipe feels.
* A live Wi-Fi scan on the P105 returned ten networks, including the active saved connection and IPv4 status. A powered BlueZ scan returned nine entries in about 3.3 seconds. With the service off the same view found the saved pairing without starting discovery. Tests did not switch the Wi-Fi connection, replace passwords, forget devices or pair a new accessory.
* The first profiling run spent about 1.2 seconds drawing the keyboard. In the final instrumented run with build-time artwork, Search submitted its first panel in 57 ms on both openings and Control Center in 118 ms. The first callbacks came at 159 and 136 ms for Search and 164 ms for Control Center. Subsequent submissions during motion were typically 20–23 ms apart. These are software timings from the preview and exclude end-to-end display latency.
* Before the last radio tile optimization, after showing both overlays and returning Home, the launcher used 19,075 KiB proportional memory, 9,452 KiB private dirty and no swap in one sample. CPU tick counts stayed unchanged over five seconds. External applications, the compositor and GPU allocations are separate.

## Remaining hardware acceptance

1. Check the board and free space, run the installer with --check, save the recovery path and start a fresh labwc session. Verify existing network and input services and test restoration with a known working SSH connection.
2. Open every dock and library entry. Test physical Power, Home, swipe, double tap on and off, and both timeouts. Measure wake latency, memory, CPU and power on battery. The dark screen alone does not prove digitizer rails are off.
3. Test Wi-Fi reconnect, time correction, Bluetooth pairing and sound using real accessories. Test the optional driver build separately from the desktop.
4. Run mini-check on the target kernel. Verify the microphone with arecord -l. Use an owner-controlled sign-in for the browser, a live workspace edit, a touch app build and update, live voice, transcription and sign-out. Verify that closing the heavy apps releases memory. Treat the device as a single-user system.

Long-duration battery use and live service compatibility still need measurement.
