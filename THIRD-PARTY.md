# Third-party code and credits

| Component | Where | License |
| --- | --- | --- |
| [borealis](https://github.com/xfangfang/borealis) (natinusala, xfangfang and contributors) and its bundled libraries (nanovg, yoga, fmt, tinyxml2, tweeny, nlohmann/json, libpulsar, ...) | `third_party/borealis/` | Apache-2.0 (`third_party/borealis/LICENSE`, `NOTICE`); bundled libraries keep their own notices |
| Local Update Tool (alzxk11) | `source/share/vendor/` | MIT (`source/share/vendor/LICENSE`) |
| Material Icons | `resources/material/` | Apache-2.0 (`resources/material/LICENSE.txt`) |

Linked at build time, from ounce-devkit: libounce (libnx for Switch 2, ISC),
drako3d (zlib-style, by fincs), libkaihen. These are not redistributed here.

Changes to borealis: `library/CMakeLists.txt` links drako3d on Switch 2, and
`include/borealis/platforms/switch2_compat/` maps `<deko3d.h(pp)>` to
libounce's `<drako3d.h(pp)>`.

Behaviour informed by, without copying code:

- **Reset Launch Version** (Cainan, MIT) and Goldleaf: the AVM/NS launch-version
  reset sequence (`source/core/launch_version.cpp`).
- **Game Vault**: the NCM backup/restore order for update data on Switch 2,
  preserving the content-meta record byte-for-byte, and NS application-manager
  commands 16/17 (`source/core/records.cpp`, `source/core/update_*.cpp`).
- **KaiDump**: kaiHEN detection and Switch 2 control-data lookup
  (`source/core/hen.cpp`, `source/core/titles.cpp`).

Fix to borealis: `RecyclerFrame::selectRowAt` (`lib/views/recycler.cpp`) no
longer reads past the end of its frame cache when a list is empty. Upstream
crashes as soon as an empty recycling list is laid out.

Fix to borealis: `RecyclerFrame` keeps the width it last laid out at per
frame (upstream used one `static` shared by every recycler), and rebuilds its
cells before drawing when they were built at a width it no longer has. A list
created inside a new tab was otherwise left with cells wider than the screen.

Addition to borealis: `RecyclerFrame::getVisibleCells()` returns the cells
on screen, so a list can update rows in place instead of reloading (which
moves the selection back to the first row).

From borealis-Switch2 (souldbminerr, branch `Ounce`, commit `4e72ec56`, the
version hpak uses): the Switch 2 selection ring in `lib/core/view.cpp`
(`s2DrawWheelBorder`, used by `View::drawHighlight` when `__SWITCH2__`). A
four-colour sweep turns around the border, replacing the Switch 1 pulsing
border and glow.
From the same commit: the Switch 2 theme colours (`lib/core/theme.cpp`: accent
`#20CBFF`, darker background and clear colour, a
`brls/dialog/background` colour) and the dialog and dropdown look that uses it
(`lib/views/dialog.cpp`, `lib/views/dropdown.cpp`: rounder corners, thinner
button separator). The sidebar uses the background colour here, not the
branch's lighter grey.
