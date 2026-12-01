// AVM/NS launch-version reset, as in Reset Launch Version (Cainan, MIT) and
// Goldleaf: AVM PushLaunchVersion(0), then NS application-manager command 36.

#include "core/launch_version.hpp"

#include "core/log.hpp"
#include "core/ns_session.hpp"
#include "core/util.hpp"

#include <cstddef>

namespace hut {

namespace {
struct NsLaunchVersionInput
{
    u32 version;
    u32 reserved;
    u64 application_id;
    u64 reserved2;
};
static_assert(sizeof(NsLaunchVersionInput) == 24, "NS launch version input size");
static_assert(offsetof(NsLaunchVersionInput, application_id) == 8, "NS launch version application offset");
} // namespace

bool readLaunchVersion(u64 application_id, u32& version)
{
    if (R_FAILED(avmInitialize()))
        return false;
    Result rc = avmGetLaunchRequiredVersion(application_id, &version);
    avmExit();
    return R_SUCCEEDED(rc);
}

void resetLaunchVersion(u64 application_id)
{
    log::line("== Reset launch version of %016llx", (unsigned long long)application_id);
    check(avmInitialize(), "Open AVM");
    struct AvmGuard { ~AvmGuard() { avmExit(); } } avmGuard;

    check(avmPushLaunchVersion(application_id, 0), "AVM push launch version");

    {
        ns::ApplicationManager manager;
        const NsLaunchVersionInput input = {0, 0, application_id, 0};
        check(serviceDispatchIn(&manager.s, 36, input), "NS push launch version");
    }

    u32 now = 0;
    if (R_SUCCEEDED(avmGetLaunchRequiredVersion(application_id, &now)))
        log::line("Launch version now %u", now);
}

} // namespace hut
