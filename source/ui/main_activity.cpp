#include "ui/main_activity.hpp"

#include "core/hen.hpp"
#include "core/log.hpp"
#include "ui/actions.hpp"
#include "ui/game_activity.hpp"
#include "ui/model.hpp"
#include "ui/widgets.hpp"

#include <yoga/Yoga.h>

#include <map>

namespace hut::ui {

namespace {

std::shared_ptr<bool> observeModel(std::function<void()> fn) { return Model::get().observe(std::move(fn)); }

bool inside(brls::View* view, brls::View* ancestor)
{
    for (; view; view = view->hasParent() ? view->getParent() : nullptr)
        if (view == ancestor)
            return true;
    return false;
}

/// Reloads a recycler, keeping the selected row (clamped to the new list)
/// and never leaving focus on a recycled cell.
void reloadKeepingFocus(brls::RecyclerFrame* recycler)
{
    brls::View* focus = brls::Application::getCurrentFocus();
    auto* cell        = dynamic_cast<brls::RecyclerCell*>(focus);
    bool ours         = cell && inside(cell, recycler);
    if (ours) {
        brls::IndexPath row = cell->getIndexPath();
        auto* source        = recycler->getDataSource();
        int sections        = source ? source->numberOfSections(recycler) : 0;
        if (row.section >= (size_t)sections)
            row = brls::IndexPath(sections ? sections - 1 : 0, 0);
        int rows = sections ? source->numberOfRows(recycler, row.section) : 0;
        if (row.row >= rows)
            row.row = rows ? rows - 1 : 0;
        if (row.row < 0)
            row.row = 0;
        recycler->setDefaultCellFocus(row);
    }
    recycler->reloadData();
    auto stack = brls::Application::getActivitiesStack();
    if (ours && !stack.empty() && stack.back() == recycler->getParentActivity())
        brls::Application::giveFocus(recycler);
}

/// Runs `show` on the next main-loop pass, once a tab being created has been
/// attached and laid out at its real width. A tab is laid out once on its own
/// while it is built; if its rows and long status text exist then, the list
/// keeps that oversized layout and runs off screen. On first launch the
/// lists are empty at that point, which is why only tab switches showed it.
void showWhenAttached(const std::shared_ptr<bool>& alive, std::function<void()> show)
{
    std::weak_ptr<bool> weak = alive;
    brls::sync([weak, show] {
        if (weak.lock())
            show();
    });
}

// ------------------------------------------------------------ game lists

class GameListSource : public brls::RecyclerDataSource
{
  public:
    explicit GameListSource(std::function<void(TitlePtr)> onSelect) : m_onSelect(std::move(onSelect)) { }
    bool shown = false; // no rows until the tab is attached and sized
    int numberOfRows(brls::RecyclerFrame*, int) override { return shown ? (int)Model::get().titles().size() : 0; }
    brls::RecyclerCell* cellForRow(brls::RecyclerFrame* recycler, brls::IndexPath index) override
    {
        auto* cell = (GameCell*)recycler->dequeueReusableCell("Game");
        cell->setTitle(*Model::get().titles().at(index.row));
        return cell;
    }
    float heightForRow(brls::RecyclerFrame*, brls::IndexPath) override { return 96; }
    void didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath index) override
    {
        m_onSelect(Model::get().titles().at(index.row));
    }

  private:
    std::function<void(TitlePtr)> m_onSelect;
};

class GameListTab : public brls::Box
{
  public:
    GameListTab(const std::string& intro, std::function<void(TitlePtr)> onSelect) : brls::Box(brls::Axis::COLUMN)
    {
        this->setGrow(1);
        this->setPadding(20, 40, 0, 40);
        m_status = makeLabel(" ", 18, true);
        m_status->setMarginBottom(10);
        m_status->setMarginLeft(20);
        this->addView(m_status);
        m_intro = intro;

        m_recycler = new brls::RecyclerFrame();
        m_recycler->setGrow(1);
        m_recycler->estimatedRowHeight = 96;
        m_recycler->registerCell("Game", [] { return GameCell::create(); });
        m_source = new GameListSource(std::move(onSelect));
        m_recycler->setDataSource(m_source);
        this->addView(m_recycler);

        m_alive = observeModel([this] { update(true); });
        showWhenAttached(m_alive, [this] {
            m_source->shown = true;
            update(true);
        });
    }

  private:
    void update(bool reload)
    {
        if (!m_source->shown)
            return;
        const auto& model = Model::get();
        if (!model.loaded())
            m_status->setText("Loading software...");
        else if (model.titles().empty())
            m_status->setText("No software found. NS returned no application records.");
        else
            m_status->setText(m_intro);
        if (!reload)
            return;
        // Same games as before (an operation refreshed one of them): update
        // the rows on screen in place, so the selection and scroll stay put.
        const size_t count = model.titles().size();
        if (count == m_rows) {
            for (auto* cell : m_recycler->getVisibleCells()) {
                auto index = cell->getIndexPath();
                if (index.row >= 0 && (size_t)index.row < count)
                    if (auto* game = dynamic_cast<GameCell*>(cell))
                        game->setTitle(*model.titles()[index.row]);
            }
            return;
        }
        m_rows = count;
        reloadKeepingFocus(m_recycler);
    }

    size_t m_rows = (size_t)-1;
    std::string m_intro;
    GameListSource* m_source;
    brls::Label* m_status;
    brls::RecyclerFrame* m_recycler;
    std::shared_ptr<bool> m_alive;
};

// -------------------------------------------------------------- backups

struct BackupGroup
{
    std::string name;
    std::vector<u8> icon;
    std::vector<UpdateBackup> backups;
};

std::vector<BackupGroup> groupBackups()
{
    std::map<u64, BackupGroup> groups;
    for (const auto& b : Model::get().backups()) {
        auto& g = groups[b.applicationId];
        g.backups.push_back(b);
        if (g.name.empty()) {
            TitlePtr t = Model::get().findTitle(b.applicationId);
            g.name     = t ? t->name : (b.name.empty() ? titleIdString(b.applicationId) : b.name);
        }
    }
    std::vector<BackupGroup> out;
    for (auto& entry : groups)
        out.push_back(std::move(entry.second));
    std::sort(out.begin(), out.end(), [](const BackupGroup& a, const BackupGroup& b) { return a.name < b.name; });
    return out;
}

std::vector<u8> readIcon(const UpdateBackup& b)
{
    std::vector<u8> icon;
    if (FILE* f = fopen(b.iconPath().c_str(), "rb")) {
        u8 buffer[16384];
        size_t n;
        while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0 && icon.size() < 0x40000)
            icon.insert(icon.end(), buffer, buffer + n);
        fclose(f);
    }
    return icon;
}

class BackupListSource : public brls::RecyclerDataSource
{
  public:
    std::vector<BackupGroup> groups;

    int numberOfSections(brls::RecyclerFrame*) override { return (int)groups.size(); }
    int numberOfRows(brls::RecyclerFrame*, int section) override { return (int)groups.at(section).backups.size(); }
    std::string titleForHeader(brls::RecyclerFrame*, int section) override { return groups.at(section).name; }
    float heightForRow(brls::RecyclerFrame*, brls::IndexPath) override { return 96; }
    brls::RecyclerCell* cellForRow(brls::RecyclerFrame* recycler, brls::IndexPath index) override
    {
        auto& group = groups.at(index.section);
        const auto& b = group.backups.at(index.row);
        if (group.icon.empty())
            group.icon = readIcon(b);
        auto* cell = (GameCell*)recycler->dequeueReusableCell("Backup");
        std::string title = "Update " + versionLabel(b.version) + (b.displayVersion.empty() ? "" : " (" + b.displayVersion + ")");
        std::string detail = b.valid ? b.created + "  ·  " + formatBytes(b.totalSize) : "Damaged: " + b.problem;
        cell->setContent(group.icon, title, detail);
        return cell;
    }
    void didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath index) override
    {
        pushBackupActivity(groups.at(index.section).backups.at(index.row));
    }
};

class BackupsTab : public brls::Box
{
  public:
    BackupsTab() : brls::Box(brls::Axis::COLUMN)
    {
        this->setGrow(1);
        this->setPadding(20, 40, 0, 40);
        m_status = makeLabel("", 18, true);
        m_status->setMarginBottom(10);
        m_status->setMarginLeft(20);
        this->addView(m_status);

        m_source   = new BackupListSource();
        m_recycler = new brls::RecyclerFrame();
        m_recycler->setGrow(1);
        m_recycler->estimatedRowHeight = 96;
        m_recycler->registerCell("Backup", [] { return GameCell::create(); });
        m_recycler->setDataSource(m_source);
        this->addView(m_recycler);

        m_alive = observeModel([this] { update(true); });
        showWhenAttached(m_alive, [this] {
            m_shown = true;
            update(true);
        });
    }

  private:
    void update(bool reload)
    {
        if (!m_shown)
            return;
        m_source->groups = groupBackups();
        size_t count     = Model::get().backups().size();
        m_status->setText(count ? std::to_string(count) + (count == 1 ? " update backup in " : " update backups in ") +
                                      std::string(kBackupRoot)
                                : "No update backups yet. Back one up from a game in Software.");
        if (reload)
            reloadKeepingFocus(m_recycler);
    }

    brls::Label* m_status;
    brls::RecyclerFrame* m_recycler;
    BackupListSource* m_source;
    bool m_shown = false;
    std::shared_ptr<bool> m_alive;
};

// ---------------------------------------------------------------- about

brls::View* makeAboutTab()
{
    auto* box = new brls::Box(brls::Axis::COLUMN);
    box->setPadding(30, 60, 30, 60);

    auto add = [box](const std::string& heading, const std::string& text) {
        auto* header = new brls::Header();
        header->setTitle(heading);
        box->addView(header);
        auto* label = makeLabel(text, 18);
        label->setMarginBottom(10);
        box->addView(label);
    };

    SetSysFirmwareVersion fw {};
    std::string firmware = R_SUCCEEDED(setsysGetFirmwareVersion(&fw)) ? std::string(fw.display_version) : "unknown";
    add("Horizon Update Tool " APP_VERSION,
        "A toolkit for Switch 2 game updates on kaiHEN: back up an installed update, restore or remove it, "
        "reset the launch version, and receive an update from a nearby console.\n\n"
        "System version: " + firmware + "\n" + hen::probe().describe() +
        "\nBackups: " + std::string(kBackupRoot) + "\nLog: " + std::string(log::path()));
    add("Good to know",
        "- Only updates are backed up, never base games or DLC. Archives stay encrypted, exactly as installed.\n"
        "- Restoring needs the base game installed. Restores go to the microSD card.\n"
        "- Restoring or removing an update changes system records. Backing up never does.\n"
        "- Keep backups for your own consoles and games. Don't share them.\n"
        "- Restoring an update does not restore licenses or save data.");
    add("Built on",
        "libounce (libnx for Switch 2) and drako3d by the ouncebrew team; kaiHEN.\n"
        "borealis (natinusala, xfangfang and contributors), Apache-2.0.\n"
        "Local Update Tool (alzxk11), MIT: the local wireless room.\n"
        "Reset Launch Version (Cainan), MIT: the launch-version reset.\n"
        "Game Vault and KaiDump: the NCM backup and restore sequence and title metadata handling.");

    auto* scroll = new brls::ScrollingFrame();
    scroll->setContentView(box);
    return scroll;
}

/// Makes a tab take the width beside the sidebar, whatever its content. With
/// the default flex basis a tab starts at its content's width (a long status
/// line), and the tab and its list then run off the right edge.
brls::View* fitTab(brls::View* view)
{
    YGNodeStyleSetFlexBasis(view->getYGNode(), 0);
    YGNodeStyleSetMinWidth(view->getYGNode(), 0);
    view->setShrink(1);
    return view;
}

} // namespace

brls::Activity* makeMainActivity()
{
    auto* tabs = new brls::TabFrame();
    tabs->addTab("Software", [] {
        return fitTab(new GameListTab("Choose a game to back up, restore or remove its update, or reset its launch version.",
                               [](TitlePtr t) { pushGameActivity(t); }));
    });
    tabs->addTab("Update Backups", [] { return fitTab(new BackupsTab()); });
    tabs->addTab("Receive Update", [] {
        return fitTab(new GameListTab("Choose a game to receive its update from a nearby console (Match Version With Local Users).",
                               [](TitlePtr t) { openLocalShare(t); }));
    });
    tabs->addSeparator();
    tabs->addTab("About", [] { return fitTab(makeAboutTab()); });

    auto* frame = new brls::AppletFrame(tabs);
    frame->setTitle("Horizon Update Tool");
    frame->setIcon("img/icon.png");
    return new brls::Activity(frame);
}

} // namespace hut::ui
