#!/usr/bin/env python3
"""Apply Vela GTK integration to a clean, checksum-verified NetSurf 3.11 tree."""
from pathlib import Path
import shutil
import subprocess
import sys

base = Path(sys.argv[1]) / "netsurf" / "frontends" / "gtk"
here = Path(__file__).resolve().parent
edits = {}


def replace(file, before, after):
    path = base / file
    original = edits.get(path, path.read_text())
    if original.count(before) != 1:
        raise ValueError(f"Expected a pristine NetSurf 3.11 file at {path}")
    edits[path] = original.replace(before, after)


def before(file, marker, addition):
    replace(file, marker, addition + "\n" + marker)


def after(file, marker, addition):
    replace(file, marker, marker + "\n" + addition)


before("gui.c", "static nserror nsgtk_init(int *pargc, char ***pargv, char **cache_home)",
       '#include "vela-seat.h"')
after("gui.c", "int main(int argc, char** argv)\n{", "\tlite_start(argc);")
after("gui.c", "\tgtk_init(pargc, pargv);", "\tlite_style();")
replace("gui.c", "back/history/forward/reloadstop/url_bar/websearch/openmenu",
        "back/forward/home/url_bar/reloadstop/newtab/openmenu")
after("gui.c", '\tnsoption_set_charp(bar_show, strdup("tool"));', """
    nsoption_set_charp(homepage_url, strdup(!g_strcmp0(getenv("VELA_DARK"),"1") ?
                        "file://" GTK_RESPATH "night.html" :
                        "file://" GTK_RESPATH "start.html"));
    nsoption_set_int(memory_cache_size, 3 * 1024 * 1024);
    nsoption_set_uint(disc_cache_size, 0);
    nsoption_set_charp(font_sans, strdup("Inter"));
    nsoption_set_int(font_size, 140);
    nsoption_set_int(font_min_size, 110);
    nsoption_set_int(max_fetchers, 6);
    nsoption_set_int(max_fetchers_per_host, 3);
    nsoption_set_bool(animate_images, false);
    nsoption_set_bool(search_url_bar, true);
    nsoption_set_charp(ca_bundle, strdup("/etc/ssl/certs/ca-certificates.crt"));
""")
before("window.c", "static struct gui_window *\ngui_window_create(struct browser_window *bw,",
       '#include "vela-touch.h"')
after("window.c", "\t/* layout signals */", "\tlite_install(g);")
after("window.c", "nsgtk_window_invalidate_area(struct gui_window *g, const struct rect *rect)\n{",
      "    lite_invalidated(g);")
after("window.c", "static void gui_window_update_extent(struct gui_window *g)\n{",
      "    lite_invalidated(g);")
after("window.c", "\tg->careth = 0;", '\tlite_mode(GTK_WIDGET(g->layout),"Web Lite");')
after("window.c", "\tg->careth = height;", '\tlite_mode(GTK_WIDGET(g->layout),"Web Lite · Private");')
after("window.c", '\tg->paned = GTK_PANED(gtk_builder_get_object(tab_builder, "hpaned1"));',
      """    gtk_widget_set_no_show_all(GTK_WIDGET(g->paned), TRUE);
    gtk_widget_hide(GTK_WIDGET(g->paned));
    gtk_widget_set_hexpand(GTK_WIDGET(g->layout), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(g->layout), TRUE);""")
replace("toolbar.c", "gtk_tool_button_set_icon_name(GTK_TOOL_BUTTON(item), iconname);",
        """if (!g_strcmp0(iconname,NSGTK_STOCK_ADD)) {
              GtkWidget *plus=gtk_label_new("+");
              gtk_tool_button_set_icon_widget(GTK_TOOL_BUTTON(item),plus);
              gtk_widget_set_name(plus,"lite-new-tab");
              gtk_widget_show(plus);
            } else {
              gtk_tool_button_set_icon_name(GTK_TOOL_BUTTON(item),iconname);
            }""")
before("toolbar.c", "static GtkToolItem *\nmake_toolbar_item_url_bar(bool sensitivity, bool edit)",
       '#include "vela-address.h"')
after("toolbar.c", "\t\tcompletion = gtk_entry_completion_new();",
      """        gtk_entry_set_placeholder_text(GTK_ENTRY(entry),"Search or enter a website");
        g_signal_connect(entry,"focus-in-event",G_CALLBACK(lite_entry_focus),NULL);
        g_signal_connect(entry,"focus-out-event",G_CALLBACK(lite_entry_focus),NULL);""")
replace("toolbar.c", """res = search_web_omni(gtk_entry_get_text(GTK_ENTRY(widget)),
\t\t\t      SEARCH_WEB_OMNI_NONE,
\t\t\t      &url);""", """res = lite_location(gtk_entry_get_text(GTK_ENTRY(widget)),&url);
        if (res == NSERROR_OK) {
            GtkWidget *top = gtk_widget_get_toplevel(widget);
            if (GTK_IS_WINDOW(top)) gtk_window_set_focus(GTK_WINDOW(top),NULL);
        }""")
before("toolbar.c", "\tnsgtk_entry_set_icon_from_icon_name(GTK_WIDGET(url_entry),",
       """    if (!g_strcmp0(icon_name,"page-info-local")) {
        icon_name = "system-search-symbolic";
    } else if (!g_strcmp0(icon_name,"page-info-secure")) {
        icon_name = "channel-secure-symbolic";
    } else if (!g_strcmp0(icon_name,"page-info-internal")) {
        icon_name = "dialog-information-symbolic";
    } else {
        icon_name = "dialog-warning-symbolic";
    }
""")
before("toolbar.c", "\tif (strcmp(url_text, gtk_entry_get_text(url_entry)) != 0) {",
       """    if (!strncmp(url_text, "file://" GTK_RESPATH, strlen("file://" GTK_RESPATH))) {
        url_text = "";
    }""")
before("scaffolding.c", "\tgtk_widget_show(GTK_WIDGET(gs->window));",
       """    gtk_window_set_decorated(gs->window,FALSE);
    gtk_window_maximize(gs->window);
    gtk_window_set_title(gs->window,"Web Lite");""")
# Avoid mirroring page titles and network addresses into system control text.
scaffold = base / "scaffolding.c"
a = edits[scaffold].index("void nsgtk_scaffolding_set_title(")
z = edits[scaffold].index("\n}", a)
replace("scaffolding.c", edits[scaffold][a:z], """void nsgtk_scaffolding_set_title(struct gui_window *gw, const char *title)
{
    (void)gw;
    (void)title;""")
images = base.parents[1] / "content/handlers/image"
webp = images / "webp.c"
decoder = webp.read_text()
if decoder.count('#include <webp/decode.h>') != 1 or 'vela-webp.h' in decoder:
    raise ValueError("Unexpected image decoder")
edits[webp] = decoder.replace("#include <webp/decode.h>",
                              '#include <webp/decode.h>\n#include "vela-webp.h"')
shutil.copyfile(here / "webp.h", images / "vela-webp.h")

# Zero vertical auto margins during the collapsing-margin pass, before
# NetSurf measures the next block. Preserve horizontal auto centering.
layout = base.parents[1] / "content/handlers/html/layout.c"
page = layout.read_text()
a = page.index("layout_next_margin_block(const css_unit_ctx *unit_len_ctx,")
z = page.index("static int layout_clear(", a)
section = page[a:z]
anchor = "box->padding, box->border);"
if section.count(anchor) != 2:
    raise ValueError("Unexpected margin code")
section = section.replace(anchor, anchor + """
                if (box->margin[TOP] == AUTO) box->margin[TOP] = 0;
                if (box->margin[BOTTOM] == AUTO) box->margin[BOTTOM] = 0;""")
edits[layout] = page[:a] + section + page[z:]
# About pages and backtraces must not expose the builder's login, host or
# checkout path. All upstream source notice and licence pages stay in place.
stamp = base.parents[1] / "tools" / "git-testament.pl"
script = stamp.read_text()
script = script.replace("= localtime();",
    "= defined($ENV{SOURCE_DATE_EPOCH}) ? gmtime($ENV{SOURCE_DATE_EPOCH}) : localtime();")
a = script.index('$testament .= "#define USERNAME')
z = script.index('$testament .= "#define WT_COMPILEDATE', a)
edits[stamp] = script[:a] + r"""$testament .= "#define USERNAME \"Vela\"\n";
$testament .= "#define GECOS \"Web Lite\"\n";
$testament .= "#define WT_ROOT \"/src/netsurf/\"\n";
$testament .= "#define WT_HOSTNAME \"armv7\"\n";
""" + script[z:]
for path, text in edits.items():
    path.write_text(text)
protocols = Path(subprocess.check_output(["pkg-config", "--variable=pkgdatadir", "wayland-protocols"],
                                       text=True).strip())
xml = protocols / "stable/viewporter/viewporter.xml"
for mode, output in [("client-header", "vela-viewporter.h"), ("private-code", "vela-viewporter.c")]:
    subprocess.run(["wayland-scanner", mode, xml, base / output], check=True)
for file in ["touch", "address", "seat", "viewport"]:
    shutil.copyfile(here / (file + ".h"), base / ("vela-" + file + ".h"))
