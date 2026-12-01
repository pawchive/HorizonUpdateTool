#include "ui/game_activity.hpp"

#include "core/records.hpp"
#include "ui/actions.hpp"
#include "ui/widgets.hpp"

#include <borealis.hpp>

namespace hut::ui {

namespace {

std::string versionWithDisplay(u32 version, const std::string& display)
{
    return versionLabel(version) + (display.empty() ? "" : " (" + display + ")");
}

brls::Box* makeTitleHeader(const std::vector<u8>& icon, const std::string& name, const std::string& line1,
                           const std::string& line2)
{
    auto* top = new brls::Box(brls::Axis::ROW);
    top->setAlignItems(brls::AlignItems::CENTER);
    top->setMarginBottom(20);
    top->addView(makeIcon(icon, 128));
    auto* text = new brls::Box(brls::Axis::COLUMN);
    text->setMarginLeft(28);
    text->setGrow(1);
    text->addView(makeLabel(name, 28));
    auto* a = makeLabel(line1, 18, true);
    a->setMarginTop(10);
    text->addView(a);
    if (!line2.empty()) {
        auto* b = makeLabel(line2, 18, true);
        b->setMarginTop(6);
        text->addView(b);
    }
    top->addView(text);
    return top;
}

class GameView : public brls::Box
{
  public:
    explicit GameView(TitlePtr title) : brls::Box(brls::Axis::COLUMN), m_title(title)
    {
        this->setGrow(1);
        const Title& t = *title;
        auto* content  = new brls::Box(brls::Axis::COLUMN);
        content->setPadding(30, 60, 30, 60);

        content->addView(makeTitleHeader(t.icon, t.name, titleIdString(t.id),
                                         t.hasBase ? std::string("Base game on ") + storageName(t.baseStorage)
                                                   : "Base game not installed"));

        auto* info = new brls::Header();
        info->setTitle("Version");
        content->addView(info);
        m_update = makeCell("Installed update", "", [] {});
        content->addView(m_update);
        m_launch = makeCell("Launch version", "", [] {});
        content->addView(m_launch);

        auto* actions = new brls::Header();
        actions->setTitle("Update Tools");
        content->addView(actions);
        content->addView(makeCell("Back up installed update", "", [title] { backUpUpdate(title); }));
        m_restore = makeCell("Restore update from a backup", "", [title] {
            auto backups = Model::get().backupsFor(title->id);
            if (backups.empty())
                showInfo("There are no backups of " + title->name + "'s update yet.");
            else if (backups.size() == 1)
                restoreBackup(backups.front());
            else
                chooseBackup(title, backups, true);
        });
        content->addView(m_restore);
        content->addView(makeCell("Remove installed update", "", [title] { removeUpdate(title); }));
        content->addView(makeCell("Reset launch version to 1.0.0", "", [title] { resetLaunch(title); }));
        content->addView(makeCell("Receive update from a nearby console", "Local wireless",
                                  [title] { openLocalShare(title); }));

        auto* manage = new brls::Header();
        manage->setTitle("Backups");
        content->addView(manage);
        m_manage = makeCell("Manage backups of this update", "", [title] {
            auto backups = Model::get().backupsFor(title->id);
            if (backups.empty())
                showInfo("There are no backups of " + title->name + "'s update yet.");
            else
                chooseBackup(title, backups, false);
        });
        content->addView(m_manage);

        auto* scroll = new brls::ScrollingFrame();
        scroll->setGrow(1);
        scroll->setContentView(content);
        this->addView(scroll);

        update();
        m_alive = Model::get().observe([this] { update(); });
    }

  private:
    void update()
    {
        const Title& t = *m_title;
        m_update->setDetailText(t.hasPatch ? versionWithDisplay(t.patchVersion, t.displayVersion) + "  ·  " +
                                                 storageName(t.patchStorage)
                                           : "None");
        m_launch->setDetailText(t.launchKnown ? versionLabel(t.launchVersion) +
                                                    (t.launchVersion ? "" : " (any version can start)")
                                              : "Not recorded");
        size_t count = Model::get().backupsFor(t.id).size();
        std::string backups = count ? std::to_string(count) + (count == 1 ? " backup" : " backups") : "No backups";
        m_restore->setDetailText(backups);
        m_manage->setDetailText(backups);
    }

    /// A list of this game's backups. `restore` restores the chosen one;
    /// otherwise its details open.
    static void chooseBackup(TitlePtr title, const std::vector<UpdateBackup>& backups, bool restore)
    {
        auto* box = new brls::Box(brls::Axis::COLUMN);
        box->setPadding(30, 60, 30, 60);
        auto* header = new brls::Header();
        header->setTitle(restore ? "Choose the update to restore" : "Backups");
        box->addView(header);
        for (const auto& b : backups)
            box->addView(makeCell(versionWithDisplay(b.version, b.displayVersion),
                                  b.valid ? b.created + "  ·  " + formatBytes(b.totalSize) : "Damaged",
                                  [b, restore] {
                                      brls::Application::popActivity(brls::TransitionAnimation::FADE, [b, restore] {
                                          if (restore)
                                              restoreBackup(b);
                                          else
                                              pushBackupActivity(b);
                                      });
                                  }));
        auto* scroll = new brls::ScrollingFrame();
        scroll->setContentView(box);
        auto* frame = new brls::AppletFrame(scroll);
        frame->setTitle(title->name);
        pushScreen(frame);
    }

    TitlePtr m_title;
    std::shared_ptr<bool> m_alive;
    brls::DetailCell* m_update;
    brls::DetailCell* m_launch;
    brls::DetailCell* m_restore;
    brls::DetailCell* m_manage;
};

class BackupView : public brls::Box
{
  public:
    explicit BackupView(const UpdateBackup& backup) : brls::Box(brls::Axis::COLUMN)
    {
        this->setGrow(1);
        std::vector<u8> icon;
        if (backup.valid && fileExists(backup.iconPath())) {
            if (FILE* f = fopen(backup.iconPath().c_str(), "rb")) {
                u8 buffer[16384];
                size_t n;
                while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0 && icon.size() < 0x40000)
                    icon.insert(icon.end(), buffer, buffer + n);
                fclose(f);
            }
        }
        auto* content = new brls::Box(brls::Axis::COLUMN);
        content->setPadding(30, 60, 30, 60);
        std::string name = backup.name.empty() ? titleIdString(backup.applicationId) : backup.name;
        content->addView(makeTitleHeader(icon, name, titleIdString(backup.applicationId),
                                         backup.valid ? "Backed up " + backup.created : "Damaged: " + backup.problem));

        auto* info = new brls::Header();
        info->setTitle("Backup");
        content->addView(info);
        if (backup.valid) {
            content->addView(makeCell("Update version", versionWithDisplay(backup.version, backup.displayVersion), [] {}));
            content->addView(makeCell("Size", formatBytes(backup.totalSize) + " in " +
                                                  std::to_string(backup.contents.size()) + " archives", [] {}));
            content->addView(makeCell("Backed up from", storageName(backup.sourceStorage), [] {}));
        }
        auto* folder = makeLabel(backup.path, 15, true);
        folder->setMarginTop(10);
        content->addView(folder);

        auto* actions = new brls::Header();
        actions->setTitle("Actions");
        content->addView(actions);
        content->addView(makeCell("Restore this update", "", [backup] { restoreBackup(backup); }));
        content->addView(makeCell("Verify backup files", "", [backup] { verify(backup); }));
        content->addView(makeCell("Delete backup", "", [backup] {
            deleteBackupWithConfirm(backup, [] { brls::Application::popActivity(); });
        }));

        auto* scroll = new brls::ScrollingFrame();
        scroll->setGrow(1);
        scroll->setContentView(content);
        this->addView(scroll);
    }
};

} // namespace

void pushGameActivity(TitlePtr title)
{
    auto* frame = new brls::AppletFrame(new GameView(title));
    frame->setTitle(title->name);
    pushScreen(frame);
}

void pushBackupActivity(const UpdateBackup& backup)
{
    auto* frame = new brls::AppletFrame(new BackupView(backup));
    frame->setTitle("Update Backup");
    pushScreen(frame);
}

} // namespace hut::ui
