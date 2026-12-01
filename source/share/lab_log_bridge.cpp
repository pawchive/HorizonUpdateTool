// Implements the vendored Local Update Tool's logging API (lab_log.h) on top
// of Horizon Update Tool's log, so the room's diagnostics land in hut.log.

#include "core/log.hpp"

#include <cstdarg>
#include <cstdio>

extern "C" {
#include "lab_log.h"
}

extern "C" bool labLogOpen(void) { return true; }
extern "C" void labLogClose(void) { }

extern "C" void labLog(const char* format, ...)
{
    char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    hut::log::line("[share] %s", buffer);
}

extern "C" void labLogResult(const char* operation, Result rc)
{
    hut::log::line("[share] %s: 0x%08x (module=%u description=%u)", operation, rc, R_MODULE(rc), R_DESCRIPTION(rc));
}

extern "C" void labLogBytes(const char* name, const void* buffer, size_t size)
{
    hut::log::bytes(name, buffer, size);
}
