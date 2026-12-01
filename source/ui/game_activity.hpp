#pragma once

#include "core/update_backup.hpp"
#include "ui/model.hpp"

namespace hut::ui {

/// Everything this app can do for one game.
void pushGameActivity(TitlePtr title);

/// Details and actions for one backup.
void pushBackupActivity(const UpdateBackup& backup);

} // namespace hut::ui
