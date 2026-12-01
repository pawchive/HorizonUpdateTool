#pragma once
// Installed games as NS sees them: name, icon, installed base/update versions
// and the launch version AVM enforces.

#include <switch.h>

#include <string>
#include <vector>

namespace hut {

struct Title
{
    u64 id = 0;
    std::string name;
    std::string displayVersion; // from the newest control data ("1.2.0")
    std::vector<u8> icon;       // JPEG

    bool hasBase      = false;
    u8 baseStorage    = 0;
    bool hasPatch     = false;
    u32 patchVersion  = 0;
    u8 patchStorage   = 0;

    bool launchKnown  = false;
    u32 launchVersion = 0;

    u64 patchId() const { return id | 0x800; }
};

/// Reads every NS application record. Safe to call from a worker thread.
std::vector<Title> loadTitles();
/// Re-reads versions and control data for one title.
void refreshTitle(Title& title);

/// Reads the name, display version and icon for `id`. Returns false when NS
/// has no control data for it.
bool readControl(u64 id, std::string& name, std::string& displayVersion, std::vector<u8>* icon);

} // namespace hut
