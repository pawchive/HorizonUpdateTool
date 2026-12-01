#include "ui/actions.hpp"

#include "core/launch_version.hpp"
#include "core/records.hpp"
#include "ui/share_activity.hpp"
#include "ui/task_activity.hpp"
#include "ui/widgets.hpp"

namespace hut::ui {

namespace {

std::string backupLabel(const UpdateBackup& b)
{
    std::string text = versionLabel(b.version);
    if (!b.displayVersion.empty())
        text += " (" + b.displayVersion + ")";
    return text;
}

/// After installing an older update, the anti-downgrade check may refuse to
/// start the game. Offer the reset when the recorded launch version is newer.
void offerLaunchReset(u64 id, u32 installedVersion)
{
    u32 launch = 0;
    if (!readLaunchVersion(id, launch) || launch <= installedVersion)
        return;
    TitlePtr title = Model::get().findTitle(id);
    confirm("The system recorded launch version " + versionLabel(launch) + ", newer than the installed " +
                versionLabel(installedVersion) + ", so it may refuse to start the game.\n\nReset the launch version now?",
            "Reset", [title] {
                if (title)
                    resetLaunch(title);
            });
}

} // namespace

void backUpUpdate(TitlePtr title)
{
    if (!title->hasPatch) {
        showInfo(title->name + " has no installed update to back up.");
        return;
    }
    confirm("Back up update " + versionLabel(title->patchVersion) + " of " + title->name +
                " to the microSD card?\n\nOnly the update is saved, never the base game.",
            "Back Up", [title] {
                Title snapshot = *title;
                runTask("Backing Up Update", [snapshot](const Progress& p) {
                    UpdateBackup b = backupUpdate(snapshot, p);
                    return "Update " + backupLabel(b) + " backed up (" + formatBytes(b.totalSize) + ").";
                }, [title](bool) { Model::get().refresh(title->id); });
            });
}

void restoreBackup(const UpdateBackup& backup)
{
    if (!backup.valid) {
        showInfo("This backup can't be restored: " + backup.problem);
        return;
    }
    TitlePtr title = Model::get().findTitle(backup.applicationId);
    if (!title || !title->hasBase) {
        showInfo("Install the base game of " + (backup.name.empty() ? titleIdString(backup.applicationId) : backup.name) +
                 " (or insert its game card) first. Only its update can be restored from this backup.");
        return;
    }
    const u64 id      = backup.applicationId;
    const u32 version = backup.version;
    auto finished = [id, version](bool ok) {
        Model::get().refresh(id);
        if (ok)
            offerLaunchReset(id, version);
    };

    if (title->hasPatch && title->patchVersion == backup.version) {
        showInfo("Update " + backupLabel(backup) + " is already installed.");
        return;
    }
    if (title->hasPatch) {
        Title current = *title;
        choose("Update " + versionLabel(title->patchVersion) + " is installed. Replace it with " +
                   backupLabel(backup) + "?\n\nReplacing removes the installed update first.",
               {{"Back Up & Replace",
                 [current, backup, finished] {
                     runTask("Replacing Update", [current, backup](const Progress& p) {
                         backupUpdate(current, p);
                         restoreUpdate(backup, true, p);
                         return "The installed update was backed up, and " + backupLabel(backup) + " was restored.";
                     }, finished);
                 }},
                {"Replace",
                 [backup, finished] {
                     runTask("Replacing Update", [backup](const Progress& p) {
                         restoreUpdate(backup, true, p);
                         return "Update " + backupLabel(backup) + " restored.";
                     }, finished);
                 }}});
        return;
    }
    confirm("Restore update " + backupLabel(backup) + " of " + title->name + " to the microSD card?", "Restore",
            [backup, finished] {
                runTask("Restoring Update", [backup](const Progress& p) {
                    restoreUpdate(backup, false, p);
                    return "Update " + backupLabel(backup) + " restored.";
                }, finished);
            });
}

void removeUpdate(TitlePtr title)
{
    if (!title->hasPatch) {
        showInfo(title->name + " has no installed update.");
        return;
    }
    const u64 id = title->id;
    auto finished = [id](bool ok) {
        Model::get().refresh(id);
        if (ok)
            offerLaunchReset(id, 0);
    };
    const bool haveBackup = [&] {
        for (const auto& b : Model::get().backupsFor(id))
            if (b.valid && b.version == title->patchVersion)
                return true;
        return false;
    }();
    Title current = *title;
    std::string text = "Remove update " + versionLabel(title->patchVersion) + " from " + title->name +
                       "? The base game and save data stay.";
    if (!haveBackup)
        text += "\n\nThere is no backup of this update yet.";
    choose(text, {{haveBackup ? "Back Up Again & Remove" : "Back Up & Remove",
                   [current, finished] {
                       runTask("Removing Update", [current](const Progress& p) {
                           backupUpdate(current, p);
                           removeInstalledUpdate(current.id, p);
                           return std::string("The update was backed up and removed.");
                       }, finished);
                   }},
                  {"Remove",
                   [id, finished] {
                       runTask("Removing Update", [id](const Progress& p) {
                           removeInstalledUpdate(id, p);
                           return std::string("The update was removed.");
                       }, finished);
                   }}});
}

void resetLaunch(TitlePtr title)
{
    std::string current = title->launchKnown ? versionLabel(title->launchVersion) : "unknown";
    const u64 id = title->id;
    confirm("Reset the launch version of " + title->name + " (now " + current +
                ") to v0 (1.0.0)?\n\nThis lets an older version of the game start again. It does not change "
                "installed software or save data.",
            "Reset", [id] {
                runTask("Resetting Launch Version", [id](const Progress& p) {
                    p.update("Resetting launch version", "", 0, 0);
                    resetLaunchVersion(id);
                    return std::string("The launch version was reset to v0 (1.0.0).");
                }, [id](bool) { Model::get().refresh(id); });
            });
}

void verify(const UpdateBackup& backup)
{
    runTask("Verifying Backup", [backup](const Progress& p) {
        verifyBackup(backup, p);
        return "Every file of " + backupLabel(backup) + " matches its recorded SHA-256 hash.";
    });
}

void deleteBackupWithConfirm(const UpdateBackup& backup, std::function<void()> afterDelete)
{
    confirm("Delete the backup of update " + backupLabel(backup) + "? This can't be undone.", "Delete",
            [backup, afterDelete] {
                try {
                    deleteBackup(backup);
                    Model::get().refresh(backup.applicationId);
                    afterDelete();
                } catch (const std::exception& e) {
                    showInfo(e.what());
                }
            });
}

void openLocalShare(TitlePtr title)
{
    if (!title->hasBase) {
        showInfo("Install the base game (or insert its game card) first. Only its update can be received.");
        return;
    }
    pushShareActivity(title);
}

} // namespace hut::ui
