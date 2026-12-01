#include "ui/model.hpp"

#include <borealis.hpp>

#include <algorithm>

namespace hut::ui {

Model& Model::get()
{
    static Model model;
    return model;
}

TitlePtr Model::findTitle(u64 id) const
{
    for (const auto& t : m_titles)
        if (t->id == id)
            return t;
    return nullptr;
}

std::vector<UpdateBackup> Model::backupsFor(u64 id) const
{
    std::vector<UpdateBackup> out;
    for (const auto& b : m_backups)
        if (b.applicationId == id)
            out.push_back(b);
    return out;
}

void Model::reload()
{
    brls::async([this] {
        auto titles  = loadTitles();
        auto backups = listBackups();
        std::sort(titles.begin(), titles.end(), [](const Title& a, const Title& b) { return a.name < b.name; });
        auto shared = std::make_shared<std::vector<TitlePtr>>();
        for (auto& t : titles)
            shared->push_back(std::make_shared<Title>(std::move(t)));
        auto sharedBackups = std::make_shared<std::vector<UpdateBackup>>(std::move(backups));
        brls::sync([this, shared, sharedBackups] {
            m_titles  = std::move(*shared);
            m_backups = std::move(*sharedBackups);
            m_loaded  = true;
            notify();
        });
    });
}

void Model::refresh(u64 id)
{
    TitlePtr title = findTitle(id);
    auto copy      = title ? std::make_shared<Title>(*title) : nullptr;
    brls::async([this, title, copy] {
        if (copy)
            refreshTitle(*copy);
        auto backups = std::make_shared<std::vector<UpdateBackup>>(listBackups());
        brls::sync([this, title, copy, backups] {
            if (title && copy)
                *title = *copy;
            m_backups = std::move(*backups);
            notify();
        });
    });
}

std::shared_ptr<bool> Model::observe(std::function<void()> observer)
{
    auto token = std::make_shared<bool>(true);
    m_observers.emplace_back(token, std::move(observer));
    return token;
}

void Model::notify()
{
    // Drop observers whose views are gone, then call the rest. Copy first:
    // an observer may create views that observe too.
    m_observers.erase(std::remove_if(m_observers.begin(), m_observers.end(),
                                     [](const auto& o) { return o.first.expired(); }),
                      m_observers.end());
    auto observers = m_observers;
    for (auto& observer : observers)
        if (!observer.first.expired())
            observer.second();
}

} // namespace hut::ui
