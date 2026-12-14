---
name: vela-icon
description: Design or refine an app icon, touch layout and portrait and landscape previews for a Vela app or game on iPad. Use alongside vela-app-builder for new local apps.
---

# Make a recognizable icon

Choose a simple silhouette from the app's purpose. Carry one accent from the interface into the icon. Draw an opaque 80 × 80 square in icon(). The system clips rounded corners. Keep meaningful details inside the middle 58 pixels. Use a limited palette, a clear foreground and strokes at least 4 pixels wide. Avoid small type, logos and downloaded assets.

For a reading list, draw a bookmark with two contrasting pages. For a timer, use a dial and one bold hand. Give each installation a distinct design. This example draws a graph.

    function icon()
      rect(0,0,80,80,0,0x094c51)
      line(16,54,33,36,6,0x9ef6ce)
      line(33,36,45,45,6,0x9ef6ce)
      line(45,45,64,23,6,0x9ef6ce)
      circle(64,23,6,0xffffff)
    end

Use vela-app check ID to inspect the icon and screen PNGs when shell commands are available. Check clipping, visual centering and contrast at dock size. For touch-only installs use vela_app create or update. The builder checks all three drawings before installing. Explain any remaining visual checks.

Use ui.dark to draw a second version of the same silhouette on a near-black base with a bright accent. Leave highlights and labels legible at small size. The launcher adds the final corner mask and handles clear or tinted styles. Check the dark icon, portrait and landscape PNGs alongside the light ones. The desktop never runs app code to draw an icon.
