#include "ui/task_activity.hpp"

#include "core/log.hpp"
#include "ui/widgets.hpp"

#include <borealis.hpp>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace hut::ui {

namespace {

struct TaskState
{
    std::mutex mutex;
    std::string phase = "Starting...";
    std::string item;
    u64 done  = 0;
    u64 total = 0;
    u64 startTick = armGetSystemTick();

    std::atomic<bool> cancel {false};
    std::atomic<bool> finished {false};
    bool succeeded = false;
    bool cancelled = false;
    std::string message;
};

class TaskView : public brls::Box
{
  public:
    TaskView(const std::string& title, TaskWork work, TaskDone done)
        : brls::Box(brls::Axis::COLUMN), m_state(std::make_shared<TaskState>()), m_done(std::move(done))
    {
        this->setJustifyContent(brls::JustifyContent::CENTER);
        this->setAlignItems(brls::AlignItems::STRETCH);
        this->setPadding(40, 120, 40, 120);
        this->setFocusable(true);
        this->setHideHighlight(true);
        this->setGrow(1);

        auto* heading = makeLabel(title, 30);
        heading->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        this->addView(heading);

        m_spinner = new brls::ProgressSpinner(brls::ProgressSpinnerSize::LARGE);
        m_spinner->setMarginTop(30);
        m_spinner->setHeight(60);
        this->addView(m_spinner);

        m_phase = makeLabel("Starting...", 22);
        m_phase->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        m_phase->setMarginTop(30);
        this->addView(m_phase);

        m_item = makeLabel(" ", 17, true);
        m_item->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        m_item->setSingleLine(true);
        m_item->setMarginTop(10);
        this->addView(m_item);

        m_bar = new ProgressBar();
        m_bar->setMarginTop(30);
        this->addView(m_bar);

        m_bytes = makeLabel(" ", 17, true);
        m_bytes->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        m_bytes->setMarginTop(12);
        this->addView(m_bytes);

        auto* note = makeLabel("Keep the console awake and the microSD card inserted.", 16, true);
        note->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        note->setMarginTop(40);
        this->addView(note);

        this->registerAction("Cancel", brls::BUTTON_B, [this](brls::View*) {
            if (!m_state->finished && !m_state->cancel.exchange(true))
                m_phase->setText("Cancelling...");
            return true;
        });
        // Swallow + so the app cannot be quit mid-operation.
        this->registerAction("", brls::BUTTON_START, [](brls::View*) { return true; }, true);

        auto state = m_state;
        appletSetMediaPlaybackState(true); // no auto-sleep while working
        // libounce cannot detach threads (std::thread::detach throws), so the
        // worker stays joinable and is joined once it reports that it finished.
        m_worker = std::thread([state, work] {
            Progress progress;
            progress.cancel = &state->cancel;
            progress.report = [state](const std::string& phase, const std::string& item, u64 done, u64 total) {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->phase = phase;
                state->item  = item;
                state->done  = done;
                state->total = total;
            };
            std::string message;
            bool ok = false, cancelled = false;
            try {
                message = work(progress);
                ok      = true;
            } catch (const Cancelled&) {
                cancelled = true;
                message   = "Cancelled.";
            } catch (const std::exception& e) {
                message = e.what();
            }
            log::line("Task finished ok=%u: %s", ok, message.c_str());
            std::lock_guard<std::mutex> lock(state->mutex);
            state->succeeded = ok;
            state->cancelled = cancelled;
            state->message   = message;
            state->finished  = true;
        });

        m_timer.setPeriod(100);
        m_timer.setCallback([this] { this->tick(); });
        m_timer.start();
    }

    ~TaskView() override
    {
        m_timer.stop();
        if (m_worker.joinable()) {
            m_state->cancel = true;
            m_worker.join();
        }
    }

  private:
    void tick()
    {
        std::string phase, item;
        u64 done, total;
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            phase = m_state->phase;
            item  = m_state->item;
            done  = m_state->done;
            total = m_state->total;
        }
        if (!m_state->cancel)
            m_phase->setText(phase);
        m_item->setText(item.empty() ? " " : item);
        if (total) {
            m_bar->setProgress((float)((double)done / (double)total));
            double seconds = (double)armTicksToNs(armGetSystemTick() - m_state->startTick) / 1e9;
            std::string speed = seconds > 1 ? "  ·  " + formatBytes((u64)(done / seconds)) + "/s" : "";
            m_bytes->setText(formatBytes(done) + " / " + formatBytes(total) + speed);
        } else {
            m_bar->setProgress(0);
            m_bytes->setText(" ");
        }

        if (!m_state->finished || m_reported)
            return;
        m_reported = true;
        m_timer.stop();
        if (m_worker.joinable())
            m_worker.join(); // it has finished; this only waits for it to return
        appletSetMediaPlaybackState(false);
        m_spinner->setVisibility(brls::Visibility::INVISIBLE);
        bool ok          = m_state->succeeded;
        std::string text = m_state->message;
        if (!ok && !m_state->cancelled)
            text = "Failed: " + text + "\n\nDetails are in " + std::string(log::path());
        TaskDone done_ = m_done;
        showInfo(text, [ok, done_] {
            brls::Application::popActivity(brls::TransitionAnimation::FADE, [ok, done_] { done_(ok); });
        });
    }

    std::shared_ptr<TaskState> m_state;
    std::thread m_worker;
    TaskDone m_done;
    brls::RepeatingTimer m_timer;
    bool m_reported = false;
    brls::Label* m_phase;
    brls::Label* m_item;
    brls::Label* m_bytes;
    ProgressBar* m_bar;
    brls::ProgressSpinner* m_spinner;
};

} // namespace

void runTask(const std::string& title, TaskWork work, TaskDone done)
{
    log::line("Task: %s", title.c_str());
    auto* frame = new brls::AppletFrame(new TaskView(title, std::move(work), std::move(done)));
    frame->setTitle(title);
    pushScreen(frame);
}

} // namespace hut::ui
