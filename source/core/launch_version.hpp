#pragma once
// The launch version AVM records for a game. The system refuses to start a
// game older than its launch version (anti-downgrade); resetting it to 0 lets
// the base version (or an older restored update) start again.

#include <switch.h>

namespace hut {

/// Reads the recorded launch version. Returns false if AVM has none.
bool readLaunchVersion(u64 application_id, u32& version);

/// Resets the recorded launch version to 0 (1.0.0) through AVM and NS.
void resetLaunchVersion(u64 application_id);

} // namespace hut
