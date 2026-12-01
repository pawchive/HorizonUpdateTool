#pragma once
// User-facing operations, with their confirmations and follow-up prompts.

#include "core/update_backup.hpp"
#include "ui/model.hpp"

namespace hut::ui {

void backUpUpdate(TitlePtr title);
void restoreBackup(const UpdateBackup& backup);
void removeUpdate(TitlePtr title);
void resetLaunch(TitlePtr title);
void verify(const UpdateBackup& backup);
void deleteBackupWithConfirm(const UpdateBackup& backup, std::function<void()> afterDelete);
void openLocalShare(TitlePtr title);

} // namespace hut::ui
