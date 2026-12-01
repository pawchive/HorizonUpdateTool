#pragma once
// Update-only backups on the SD card, and restoring/removing installed updates.
//
// A backup is a folder under sdmc:/switch/HorizonUpdateTool/backups/<TitleID>/
// holding the update's NCA archives exactly as NCM stores them (still
// encrypted), the update's content-meta database record byte-for-byte, and a
// manifest.json with SHA-256 hashes of everything. Base games and DLC are
// never backed up.

#include "core/titles.hpp"
#include "core/util.hpp"

#include <switch.h>

#include <string>
#include <vector>

namespace hut {

struct BackupContent
{
    NcmContentInfo info {};
    std::string file;
    u64 size = 0;
    std::string sha256;
};

struct UpdateBackup
{
    std::string path;          // backup folder
    u64 applicationId = 0;
    u32 version       = 0;
    std::string name;
    std::string displayVersion;
    std::string created;
    u8 sourceStorage  = 0;
    std::string recordFile;
    std::string recordSha256;
    u64 recordSize    = 0;
    std::vector<BackupContent> contents;
    u64 totalSize     = 0;

    bool valid = false;        // manifest parsed and consistent
    std::string problem;       // why not, when !valid

    std::string iconPath() const { return path + "/icon.jpg"; }
};

/// Every backup on the SD card, newest first. Invalid ones are included
/// with `valid == false` so they can be inspected or deleted.
std::vector<UpdateBackup> listBackups();
std::vector<UpdateBackup> listBackups(u64 application_id);

/// Backs up the installed update of `title`. Read-only for the console.
UpdateBackup backupUpdate(const Title& title, const Progress& progress);

/// Re-hashes every file of a backup.
void verifyBackup(const UpdateBackup& backup, const Progress& progress);

/// Deletes a backup folder. Only paths inside the backup root are accepted.
void deleteBackup(const UpdateBackup& backup);

/// Installs a backed-up update to the microSD card and publishes it to NS.
/// If a different update is installed and `replaceInstalled` is set, that
/// update is removed first; otherwise this fails without changes.
void restoreUpdate(const UpdateBackup& backup, bool replaceInstalled, const Progress& progress);

/// Removes the installed update of `application_id`, leaving the base game.
void removeInstalledUpdate(u64 application_id, const Progress& progress);

/// Rolls back a restore that was interrupted (power loss, crash). Returns a
/// message to show, or an empty string when there was nothing to do.
std::string recoverInterruptedRestore();

} // namespace hut
