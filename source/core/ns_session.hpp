#pragma once
// Access to NS (the application-manager service). libounce keeps one shared
// NS session; this module opens it after kaiHEN is probed (as Game Vault,
// Local Update Tool and Reset Launch Version do), and reopens it if the
// session handle is found closed, then retries the call once.

#include <switch.h>

#include <functional>

namespace hut::ns {

/// Opens NS. Call once from main() after hen::probe().
Result open();
/// Closes NS at exit.
void close();

/// Runs `call`, which uses libounce's NS session. If it fails because the
/// session handle is gone, NS is reopened and `call` runs once more.
Result call(const char* what, const std::function<Result()>& call);

/// Opens an IApplicationManagerInterface session (close it with serviceClose).
Result openApplicationManager(Service* out);

/// Owns an application-manager session; throws hut::Error when it can't open.
struct ApplicationManager
{
    Service s {};
    ApplicationManager();
    ~ApplicationManager();
    ApplicationManager(const ApplicationManager&)            = delete;
    ApplicationManager& operator=(const ApplicationManager&) = delete;
};

} // namespace hut::ns
