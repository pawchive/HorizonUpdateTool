// Horizon Update Tool: a Switch 2 (kaiHEN) toolkit for game updates.

#include "core/crash.hpp"
#include "core/hen.hpp"
#include "core/log.hpp"
#include "core/ns_session.hpp"
#include "core/records.hpp"
#include "core/update_backup.hpp"
#include "ui/main_activity.hpp"
#include "ui/model.hpp"
#include "ui/widgets.hpp"

#include <borealis.hpp>

#ifndef __SWITCH2__
#error Horizon Update Tool must be built against libounce for Switch 2.
#endif

int main(int argc, char* argv[])
{
    hut::log::open();
    hut::crash::install();
    if (FILE* file = hut::log::file()) {
        brls::Logger::setThreadSafeLogging(true);
        brls::Logger::setLogLevel(brls::LogLevel::LOG_WARNING);
        brls::Logger::setLogOutput(file);
    }
    const hut::hen::Status& hen = hut::hen::probe();
    hut::log::line("%s", hen.describe().c_str());
    hut::ns::open();

    // Roll back a restore that a crash or power loss interrupted.
    std::string recovery = hut::recoverInterruptedRecordChange();
    std::string restored = hut::recoverInterruptedRestore();
    if (!restored.empty())
        recovery += (recovery.empty() ? "" : "\n\n") + restored;

    if (!brls::Application::init()) {
        hut::log::line("borealis init failed");
        return EXIT_FAILURE;
    }
    brls::Application::createWindow("Horizon Update Tool");
    brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::DARK);
    brls::Application::setGlobalQuit(true);

    brls::Application::pushActivity(hut::ui::makeMainActivity());
    hut::ui::Model::get().reload();

    if (!hen.usable())
        hut::ui::showInfo(hen.describe() + "\n\nBacking up may still work. Restoring, removing and receiving "
                                           "updates need kaiHEN.");
    if (!recovery.empty())
        hut::ui::showInfo(recovery);

    while (brls::Application::mainLoop())
        ;

    hut::ns::close();
    hut::hen::shutdown();
    hut::log::line("Exit");
    hut::log::close();
    return EXIT_SUCCESS;
}
