#pragma once
// App-wide state the tabs display: installed titles and backups. Loaded on a
// worker thread; observers are notified on the UI thread.

#include "core/titles.hpp"
#include "core/update_backup.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace hut::ui {

using TitlePtr = std::shared_ptr<Title>;

class Model
{
  public:
    static Model& get();

    bool loaded() const { return m_loaded; }
    const std::vector<TitlePtr>& titles() const { return m_titles; }
    const std::vector<UpdateBackup>& backups() const { return m_backups; }

    TitlePtr findTitle(u64 id) const;
    std::vector<UpdateBackup> backupsFor(u64 id) const;

    /// Reloads everything in the background.
    void reload();
    /// Re-reads one title and all backups (after an operation).
    void refresh(u64 id);

    /// Calls `observer` on the UI thread whenever the data changes, for as
    /// long as the returned token is kept alive.
    std::shared_ptr<bool> observe(std::function<void()> observer);

  private:
    void notify();

    bool m_loaded = false;
    std::vector<TitlePtr> m_titles;
    std::vector<UpdateBackup> m_backups;
    std::vector<std::pair<std::weak_ptr<bool>, std::function<void()>>> m_observers;
};

} // namespace hut::ui
