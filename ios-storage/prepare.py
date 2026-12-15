#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Make the local Vela app for a P105 already running the iOS 9 Cascadia package."""
from pathlib import Path
import os
import plistlib
import re
import sys

where = Path(__file__).resolve().parent
upstream, output = map(lambda p: Path(p).resolve(), sys.argv[1:3])
output.mkdir(mode=0o700, parents=True, exist_ok=True)
assets = where.parent / "docs" / "vela.svg"
plist = plistlib.loads((upstream / "Info.plist").read_bytes())
assert plist["CFBundleIdentifier"] == "org.cascadia.boot"
assert plist["CFBundleExecutable"] == "Cascadia"
plist.update(CFBundleDisplayName="Vela", CFBundleName="Vela",
             CFBundleShortVersionString="1.6.0", CFBundleVersion="160",
             MinimumOSVersion="9.3", UIViewControllerBasedStatusBarAppearance=True,
             CFBundleURLTypes=[dict(CFBundleURLName="org.cascadia.boot",
                                    CFBundleURLSchemes=["cascadia-boot", "vela"])])
(output / "Info.plist").write_bytes(plistlib.dumps(plist))
# iOS applies the rounded icon mask itself.
(output / "icon.svg").write_text(assets.read_text().replace(' rx="25"', ''))
html = (where / "manager.html").read_text()
for key, file in (("STORAGE", "storage.html"), ("STORAGE_JS", "storage.js"),
                  ("STYLE", "manager.css"), ("SCRIPT", "manager.js")):
    needle = f"<!--{key}-->"
    assert html.count(needle) == 1
    html = html.replace(needle, (where / file).read_text())
for name in ("home-logo", "kernel-logo"):
    icon = assets.read_text().replace('id="sea"', f'id="{name}"').replace('url(#sea)', f'url(#{name})')
    html = html.replace("<!--ICON-->", icon, 1)
html, count = re.subn(r'(<button class="lineitem[^>]*>)(.*?)(</button>)',
                      r'\1<span class="row-inner">\2</span>\3', html, flags=re.S)
assert count == 5
(output / "index.html").write_text(html)

pair = os.environ.get("VELA_BOOT_PAIR")
if not pair:
    print("Front end only. The original helper remains in charge of boot.")
    sys.exit(0)
# The profile identifiers are specific to the local build. Never distribute
# a generated header or binary containing them.
entries = []
for line in Path(pair).read_text().splitlines():
    name, size, sha, legacy = line.split()
    assert name in ("Original", "Vela") and 1048576 < int(size) < 41943040
    assert re.fullmatch("[0-9a-f]{64}", sha) and re.fullmatch("[0-9a-f]{40}", legacy)
    entries.append((name, int(size), sha, legacy))
if [e[0] for e in entries] != ["Original", "Vela"] or any(a == b for a, b in zip(*entries)):
    raise ValueError("Two distinct, pinned local boot images are required")
data = "static const struct kernel_digest kernels[2] = {\n"
for _, size, sha, legacy in entries:
    data += '    {%dL, "%s", "%s"},\n' % (size, sha, legacy)
(output / "device-pair.h").write_text(data + "};\n")
(output / "device-pair.h").chmod(0o600)

# Retain the installed project's device checks and boot sequence. This build
# exposes only status, boot, local verification and the two fixed selections.
base = (upstream / "helper.c").read_text()
a = base.index("#include <CommonCrypto/CommonDigest.h>")
b = base.index("static const char *want_of")
main = base.index("int main(int argc, char **argv)")
status = base.index('if (!strcmp(argv[1], "status"))', main)
details = base.index("read_tag(RELEASE_PREV", status)
boot = base.index('if (strcmp(argv[1], "boot"))', details)
assert a < b < main < status < details < boot
src = base[a:b].replace("buf[1 << 20]", "buf[128 << 10]")
src = src.replace("O_RDONLY);\n\tint i;", "O_RDONLY | O_NOFOLLOW);\n\tint i;")
src += '\n#include "Profiles.h"\n'
src += base[main:details].replace("prev[64], channel[32], ", "").replace(
    "if (argc != 2)", "if (argc != 2 || (getuid() != 0 && getuid() != MOBILE))").replace(
    'sysctl_str("hw.machine", model, sizeof(model));',
    'if (!root || profile_lock() < 0) return 1;\n\tsysctl_str("hw.machine", model, sizeof(model));')
src += r'''
        int where[3];
        int local = manifest && mib >= MIN_VOLUME_MIB &&
              !strcmp(model, MODEL) && !strcmp(build, BUILD) && profile_manifest();
        int both = local && profile_layout(where, 0);
        int active = local ? active_profile() : SLOT_INVALID;
        printf("],\"kernel\":\"%s\",\"switchable\":%d,\"repair\":%d}\n",
               profile_name(active), both, both && (bad || where[2] != SLOT_EMPTY));
        return 0;
    }
    if (!manifest || !profile_manifest() || mib < MIN_VOLUME_MIB ||
        strcmp(model,MODEL) || strcmp(build,BUILD)) return 1;
    if (!strcmp(argv[1],"verify")) return select_local_profile(-1);
    if (!strcmp(argv[1],"select-vela")) return select_local_profile(ACCELERATED);
    if (!strcmp(argv[1],"select-original")) return select_local_profile(ORIGINAL);
    if (active_profile() < 0) return 1;
    '''
src += base[boot:]
assert 'update(release)' not in src and 'execl(KLOADER' in src
(output / "helper.c").write_text(src)
print("Prepared the two local kernel choices. No network updater is linked.")
