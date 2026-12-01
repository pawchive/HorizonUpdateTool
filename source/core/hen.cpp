#include "core/hen.hpp"

#include "core/log.hpp"
#include "core/util.hpp"

#include <kaihen.h>

namespace hut::hen {

static Status s_status;
static bool s_probed = false;
static Service s_session {};
static Service s_smProxy {};

std::string Status::describe() const
{
    if (!detected)
        return "kaiHEN was not detected. Start kaiHEN, then open this app from hbmenu.";
    if (!session)
        return "kaiHEN's homebrew session is unavailable (" + formatResult(sessionResult) + ").";
    if (R_FAILED(initResult))
        return "kaiHEN reported a startup failure (" + formatResult(initResult) + ").";
    if (protocol < kMinimumProtocol)
        return "kaiHEN is too old (protocol " + std::to_string(protocol) + "). Update kaiHEN.";
    std::string text = "kaiHEN protocol " + std::to_string(protocol);
    if (!loaderOverride)
        text += " (hbloader did not pass fsp-ldr; content access may be limited)";
    return text;
}

const Status& probe()
{
    if (s_probed)
        return s_status;
    s_probed = true;

    s_status.detected       = hosversionIsKaiHEN();
    s_status.loaderOverride = smGetServiceOverride(smEncodeName("fsp-ldr")) != INVALID_HANDLE;
    if (!s_status.detected) {
        log::line("kaiHEN not detected");
        return s_status;
    }

    Service ro {};
    Result rc = kaihenGetRoSession(&ro);
    log::result("kaiHEN RO session", rc);
    if (R_SUCCEEDED(rc))
        rc = kaihenOpenHomebrewSession(&ro, &s_session);
    log::result("kaiHEN homebrew session", rc);
    s_status.sessionResult = rc;
    if (R_FAILED(rc))
        return s_status;
    s_status.session = true;

    HenStatus status {};
    rc = henGetStatus(&s_session, &status);
    log::result("HEN GetStatus", rc);
    if (R_FAILED(rc)) {
        s_status.session       = false;
        s_status.sessionResult = rc;
        return s_status;
    }
    s_status.protocol   = status.protocol_version;
    s_status.initResult = status.initialization_result;
    log::line("HEN protocol=%u init=0x%08x fsp-ldr=%u", status.protocol_version,
              status.initialization_result, s_status.loaderOverride);
    return s_status;
}

Service* serviceManagerProxy()
{
    if (serviceIsActive(&s_smProxy))
        return &s_smProxy;
    if (!probe().usable())
        return nullptr;
    Handle handle = INVALID_HANDLE;
    Result rc = henGetServiceManager(&s_session, &handle);
    log::result("HEN GetServiceManager", rc);
    if (R_FAILED(rc))
        return nullptr;
    serviceCreate(&s_smProxy, handle);
    return &s_smProxy;
}

void shutdown()
{
    serviceClose(&s_smProxy);
    serviceClose(&s_session);
}

} // namespace hut::hen
