#include "core/log.hpp"

#include "core/util.hpp"

#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace hut::log {

static FILE* s_file = nullptr;
static std::recursive_mutex s_mutex;
static const char* kPath = "sdmc:/switch/HorizonUpdateTool/hut.log";

bool open()
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    makeDirectories(kAppRoot);
    s_file = fopen(kPath, "w");
    line("=== Horizon Update Tool %s ===", APP_VERSION);
    return s_file != nullptr;
}

void close()
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    if (s_file)
        fclose(s_file);
    s_file = nullptr;
}

const char* path() { return kPath; }

FILE* file() { return s_file; }

static void vline(const char* format, va_list args)
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    if (!s_file)
        return;
    fprintf(s_file, "[%llu] ", (unsigned long long)armTicksToNs(armGetSystemTick()) / 1000000ULL);
    vfprintf(s_file, format, args);
    fputc('\n', s_file);
    fflush(s_file);
}

void line(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vline(format, args);
    va_end(args);
}

void result(const char* operation, Result rc)
{
    line("%s: 0x%08x (%s)", operation, rc, R_SUCCEEDED(rc) ? "ok" : formatResult(rc).c_str());
}

void bytes(const char* name, const void* data, size_t size)
{
    std::lock_guard<std::recursive_mutex> lock(s_mutex);
    line("%s (%zu bytes):", name, size);
    if (!s_file)
        return;
    const u8* p = static_cast<const u8*>(data);
    for (size_t i = 0; i < size; i++)
        fprintf(s_file, "%02x%s", p[i], (i % 16 == 15) ? "\n" : " ");
    if (size % 16)
        fputc('\n', s_file);
    fflush(s_file);
}

} // namespace hut::log
