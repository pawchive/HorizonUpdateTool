#include "core/ns_session.hpp"

#include "core/log.hpp"
#include "core/util.hpp"

#include <mutex>

namespace hut::ns {

namespace {

std::recursive_mutex s_mutex;
bool s_open = false;

// svcSendSyncRequest fails with these when the session handle was closed in
// this process, or when the server closed its end.
constexpr Result kInvalidHandle = MAKERESULT(Module_Kernel, KernelError_InvalidHandle);
constexpr Result kSessionClosed = MAKERESULT(Module_Kernel, KernelError_ConnectionClosed);

bool sessionLost(Result rc) { return rc == kInvalidHandle || rc == kSessionClosed; }

u32 getterHandle()
{
    Service* getter = nsGetServiceSession_GetterInterface();
    return getter ? getter->session : 0;
}

void logOverrides()
{
    static const char* const names[] = {"ns:am2", "ns:ro", "ns:rt", "ns:rid", "ns:web", "ns:ec"};
    for (const char* name : names) {
        Handle h = smGetServiceOverride(smEncodeName(name));
        if (h != INVALID_HANDLE)
            log::line("Service override %s: handle 0x%08x", name, h);
    }
}

Result reopen(const char* what, Result failure)
{
    log::line("NS session lost during %s (%s, getter handle 0x%08x); reopening", what,
              formatResult(failure).c_str(), getterHandle());
    if (s_open)
        nsExit();
    s_open = false;
    Result rc = nsInitialize();
    log::result("Reopen NS", rc);
    s_open = R_SUCCEEDED(rc);
    if (s_open)
        log::line("NS getter handle now 0x%08x", getterHandle());
    return rc;
}

} // namespace

Result open()
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    if (s_open)
        return 0;
    logOverrides();
    Result rc = nsInitialize();
    log::result("Open NS", rc);
    s_open = R_SUCCEEDED(rc);
    if (s_open)
        log::line("NS getter handle 0x%08x", getterHandle());
    return rc;
}

void close()
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    if (s_open)
        nsExit();
    s_open = false;
}

Result call(const char* what, const std::function<Result()>& fn)
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    if (!s_open) {
        Result rc = nsInitialize();
        log::result("Open NS (late)", rc);
        if (R_FAILED(rc))
            return rc;
        s_open = true;
    }
    Result rc = fn();
    if (!sessionLost(rc))
        return rc;
    Result reopened = reopen(what, rc);
    if (R_FAILED(reopened))
        return rc;
    rc = fn();
    if (R_FAILED(rc))
        log::result("Retry after reopening NS", rc);
    return rc;
}

Result openApplicationManager(Service* out)
{
    return call("open application manager", [out] { return nsGetApplicationManagerInterface(out); });
}

ApplicationManager::ApplicationManager()
{
    check(openApplicationManager(&s), "Open NS application manager");
}

ApplicationManager::~ApplicationManager() { serviceClose(&s); }

} // namespace hut::ns
