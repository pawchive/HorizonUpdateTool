# Vendored: Local Update Tool

These files come from Local Update Tool (alzxk11)
by Alex K, under the MIT license in `LICENSE`. They implement the custom
"Match Version With Local Users" room that lets a kaiHEN Switch 2 receive a
game update from another console through NS's own receive/verify/install path.

Changes from upstream:

- `main.c` (console UI) is not included; `source/share/local_share.cpp` drives
  the room from Horizon Update Tool's UI instead.
- `lab_log.c` is not included; `source/share/lab_log_bridge.cpp` implements
  `lab_log.h` on top of Horizon Update Tool's log.

Keep these files otherwise identical to upstream so they can be refreshed.
