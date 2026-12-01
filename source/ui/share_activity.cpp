#include "ui/share_activity.hpp"

#include "share/local_share.hpp"
#include "ui/model.hpp"
#include "ui/widgets.hpp"

#include <borealis.hpp>

namespace hut::ui {

namespace {

class ShareView : public brls::Box
{
  public:
    explicit ShareView(TitlePtr title) : brls::Box(brls::Axis::COLUMN), m_title(title)
    {
        this->setPadding(30, 60, 30, 60);
        this->setFocusable(true);
        this->setHideHighlight(true);
        this->setGrow(1);

        auto* top = new brls::Box(brls::Axis::ROW);
        top->setAlignItems(brls::AlignItems::CENTER);
        top->addView(makeIcon(title->icon, 96));
        auto* names = new brls::Box(brls::Axis::COLUMN);
        names->setMarginLeft(24);
        names->addView(makeLabel(title->name, 26));
        m_current = makeLabel(currentText(), 18, true);
        m_current->setMarginTop(8);
        names->addView(m_current);
        // Model::refresh updates the title in place; show its new version.
        m_observer = Model::get().observe([this] { m_current->setText(currentText()); });
        top->addView(names);
        this->addView(top);

        auto* steps = makeLabel(
            "1. On the other console, highlight " + title->name +
                " on the HOME Menu, press +, then choose Software Update > Match Version With Local Users.\n"
                "2. Join the room this console is hosting.\n"
                "3. When the other console appears below, press A here to receive its update.\n\n"
                "This console always receives; the other console is never changed. Back up this console's "
                "update first if you may want it back.",
            18);
        steps->setMarginTop(30);
        this->addView(steps);

        m_phase = makeLabel("Opening room...", 24);
        m_phase->setMarginTop(36);
        this->addView(m_phase);
        m_players = makeLabel(" ", 18, true);
        m_players->setMarginTop(10);
        this->addView(m_players);
        m_bar = new ProgressBar();
        m_bar->setMarginTop(24);
        m_bar->setVisibility(brls::Visibility::INVISIBLE);
        this->addView(m_bar);
        m_bytes = makeLabel(" ", 17, true);
        m_bytes->setMarginTop(10);
        this->addView(m_bytes);

        m_receiveAction = this->registerAction("Receive", brls::BUTTON_A, [](brls::View*) {
            if (share::snapshot().phase == share::Phase::Ready)
                share::receive();
            return true;
        });
        this->registerAction("Close Room", brls::BUTTON_B, [this](brls::View*) {
            auto phase = share::snapshot().phase;
            if (phase == share::Phase::Installing || phase == share::Phase::Finishing) {
                brls::Application::notify("Installing - please wait.");
                return true;
            }
            if (phase == share::Phase::Receiving || phase == share::Phase::Preparing) {
                confirm("Stop receiving? Nothing will be installed.", "Stop", [this] { this->leave(); });
                return true;
            }
            this->leave();
            return true;
        });
        this->registerAction("", brls::BUTTON_START, [](brls::View*) { return true; }, true);

        share::open(title->id);
        appletSetMediaPlaybackState(true);
        m_timer.setPeriod(100);
        m_timer.setCallback([this] { this->tick(); });
        m_timer.start();
    }

    ~ShareView() override
    {
        m_timer.stop();
        share::close();
        appletSetMediaPlaybackState(false);
    }

  private:
    std::string currentText() const { return "This console: " + updateSummary(*m_title); }

    void leave()
    {
        m_timer.stop();
        share::close();
        u64 id = m_title->id;
        brls::Application::popActivity(brls::TransitionAnimation::FADE, [id] { Model::get().refresh(id); });
    }

    void tick()
    {
        share::Snapshot s = share::snapshot();
        m_phase->setText(std::string(share::phaseName(s.phase)) + (s.message.empty() ? "" : " - " + s.message));
        std::string players = s.localName.empty() ? " " : "Host: " + s.localName + " (this console)";
        if (s.peerJoined)
            players += "    Joined: " + (s.peerName.empty() ? std::string("Switch") : s.peerName);
        m_players->setText(players);
        if (s.total) {
            m_bar->setVisibility(brls::Visibility::VISIBLE);
            m_bar->setProgress((float)((double)s.received / (double)s.total));
            m_bytes->setText(formatBytes(s.received) + " / " + formatBytes(s.total));
        }
        if (s.phase == share::Phase::Done && !m_finished) {
            m_finished = true;
            Model::get().refresh(m_title->id); // re-reads the installed version
            showInfo(s.message.empty() ? "The update was installed." : s.message);
        }
    }

    TitlePtr m_title;
    brls::RepeatingTimer m_timer;
    brls::ActionIdentifier m_receiveAction;
    bool m_finished = false;
    std::shared_ptr<bool> m_observer;
    brls::Label* m_current;
    brls::Label* m_phase;
    brls::Label* m_players;
    brls::Label* m_bytes;
    ProgressBar* m_bar;
};

} // namespace

void pushShareActivity(TitlePtr title)
{
    auto* frame = new brls::AppletFrame(new ShareView(title));
    frame->setTitle("Receive Update From Nearby Console");
    pushScreen(frame);
}

} // namespace hut::ui
