// Service setup before main(). This replaces borealis's switch_wrapper.c.
// NS is opened in main() after kaiHEN is probed (core/ns_session.cpp).
// Sockets are left uninitialized because the local-share room opens its own
// system sockets through kaiHEN, and libnx sockets cannot be opened twice.

#include <switch.h>

void userAppInit(void)
{
    appletLockExit();
    romfsInit();
    plInitialize(PlServiceType_User);
    setsysInitialize();
    setInitialize();
    psmInitialize();
    nifmInitialize(NifmServiceType_User);
    lblInitialize();
}

void userAppExit(void)
{
    lblExit();
    nifmExit();
    psmExit();
    setExit();
    setsysExit();
    plExit();
    romfsExit();
    appletUnlockExit();
}
