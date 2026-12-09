# dmgbuild settings for tools/package-macos.sh: touchUnlock.app on the left, the link to
# Applications on the right, the read-me and the licence below. dmgbuild writes the
# .DS_Store itself (no Finder scripting). package-macos.sh passes -D stage=<folder>.
import os

stage = defines["stage"]  # noqa: F821 (dmgbuild provides `defines`)

format = "UDZO"
filesystem = "HFS+"
files = [os.path.join(stage, n) for n in ("touchUnlock.app", "README.txt", "LICENSE.txt")]
symlinks = {"Applications": "/Applications"}
icon_locations = {
    "touchUnlock.app": (150, 130),
    "Applications": (410, 130),
    "README.txt": (150, 320),
    "LICENSE.txt": (410, 320),
}
window_rect = ((200, 160), (560, 460))
default_view = "icon-view"
show_status_bar = False
show_tab_view = False
show_toolbar = False
show_pathbar = False
show_sidebar = False
icon_size = 96
text_size = 12
arrange_by = None
