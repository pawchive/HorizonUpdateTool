#pragma once
// Small helpers shared by the core modules: errors, formatting, progress.

#include <switch.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>

namespace hut {

/// Root folder on the SD card for everything this app writes.
constexpr const char* kAppRoot    = "sdmc:/switch/HorizonUpdateTool";
constexpr const char* kBackupRoot = "sdmc:/switch/HorizonUpdateTool/backups";

/// An operation failed. `rc` is the Horizon result when one caused it.
class Error : public std::runtime_error
{
  public:
    explicit Error(const std::string& message, Result rc = 0)
        : std::runtime_error(message), rc(rc) { }
    Result rc;
};

/// Thrown when the user cancels a running operation.
class Cancelled : public Error
{
  public:
    Cancelled() : Error("Cancelled.") { }
};

/// Throws Error (and logs) if `rc` failed.
void check(Result rc, const char* what);
/// Throws Error with `message` if `condition` is false.
void require(bool condition, const std::string& message);

std::string hex(const void* data, size_t size);
std::string titleIdString(u64 id);              // "0100ABCD12340000"
std::string formatBytes(u64 bytes);             // "1.25 GB"
std::string formatResult(Result rc);            // "2002-1234 (0x...)"
std::string versionLabel(u32 version);          // "v196608"
u32 updateNumber(u32 version);                  // version >> 16
std::string timestamp();                        // "2026-11-27 08:10:00"
std::string timestampCompact();                 // "20261127-081000"

/// Progress reporting and cancellation for long operations, which run on a
/// worker thread. `report` must be thread-safe (the UI marshals it).
struct Progress
{
    std::function<void(const std::string& phase, const std::string& item, u64 done, u64 total)> report;
    std::atomic<bool>* cancel = nullptr;

    void update(const std::string& phase, const std::string& item, u64 done, u64 total) const
    {
        if (report)
            report(phase, item, done, total);
    }
    void throwIfCancelled() const
    {
        if (cancel && cancel->load())
            throw Cancelled();
    }
};

/// Creates every missing directory of `path`.
void makeDirectories(const std::string& path);
/// Removes a directory tree. Returns false if something could not be removed.
bool removeTree(const std::string& path);
bool fileExists(const std::string& path);
/// Free bytes on the SD card.
u64 sdFreeSpace();

/// Fails unless `application_id` has no running process (so its content and
/// records are not in use). The game hosting kaiHEN counts as running.
void requireNotRunning(u64 application_id);

} // namespace hut
