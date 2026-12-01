#pragma once
// kaiHEN detection, and the HEN service-manager proxy the local-share room
// uses to reach ldn:s / bsd:s / avm.

#include <switch.h>

#include <string>

namespace hut::hen {

/// Oldest HEN protocol this app accepts (the local-share room needs 6).
constexpr u32 kMinimumProtocol = 6;

struct Status
{
    bool detected        = false; // hosversionIsKaiHEN()
    bool session         = false; // homebrew session opened
    bool loaderOverride  = false; // hbloader passed fsp-ldr
    u32 protocol         = 0;
    Result initResult    = 0;
    Result sessionResult = 0;
    bool usable() const { return detected && session && R_SUCCEEDED(initResult) && protocol >= kMinimumProtocol; }
    std::string describe() const;
};

/// Probes kaiHEN once and keeps the homebrew session for the app's lifetime.
const Status& probe();

/// HEN's SM proxy session, opened on first use. Null when unavailable.
Service* serviceManagerProxy();

/// Closes the sessions opened by this module.
void shutdown();

} // namespace hut::hen
