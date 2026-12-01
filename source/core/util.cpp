#include "core/util.hpp"

#include "core/log.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <ctime>

namespace hut {

void check(Result rc, const char* what)
{
    if (R_FAILED(rc)) {
        log::result(what, rc);
        throw Error(std::string(what) + " failed (" + formatResult(rc) + ").", rc);
    }
}

void require(bool condition, const std::string& message)
{
    if (!condition) {
        log::line("FAILED: %s", message.c_str());
        throw Error(message);
    }
}

std::string hex(const void* data, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    const u8* bytes = static_cast<const u8*>(data);
    std::string out;
    out.reserve(size * 2);
    for (size_t i = 0; i < size; i++) {
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 15];
    }
    return out;
}

std::string titleIdString(u64 id)
{
    char buffer[17];
    snprintf(buffer, sizeof(buffer), "%016llX", (unsigned long long)id);
    return buffer;
}

std::string formatBytes(u64 bytes)
{
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = (double)bytes;
    unsigned unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        unit++;
    }
    char buffer[32];
    snprintf(buffer, sizeof(buffer), unit ? "%.2f %s" : "%.0f %s", value, units[unit]);
    return buffer;
}

std::string formatResult(Result rc)
{
    char buffer[40];
    snprintf(buffer, sizeof(buffer), "%04u-%04u, 0x%08x", 2000 + R_MODULE(rc), R_DESCRIPTION(rc), rc);
    return buffer;
}

std::string versionLabel(u32 version)
{
    return "v" + std::to_string(version);
}

u32 updateNumber(u32 version)
{
    return version >> 16;
}

static std::string formatTime(const char* format)
{
    time_t now = time(nullptr);
    struct tm local {};
    localtime_r(&now, &local);
    char buffer[40];
    strftime(buffer, sizeof(buffer), format, &local);
    return buffer;
}

std::string timestamp() { return formatTime("%Y-%m-%d %H:%M:%S"); }
std::string timestampCompact() { return formatTime("%Y%m%d-%H%M%S"); }

void makeDirectories(const std::string& path)
{
    // Skip the device prefix ("sdmc:/").
    size_t start = path.find(":/");
    start = start == std::string::npos ? 1 : start + 2;
    for (size_t at = path.find('/', start); ; at = path.find('/', at + 1)) {
        std::string part = path.substr(0, at);
        if (!part.empty())
            mkdir(part.c_str(), 0777);
        if (at == std::string::npos)
            break;
    }
}

bool removeTree(const std::string& path)
{
    struct stat st {};
    if (lstat(path.c_str(), &st) != 0)
        return true;
    if (!S_ISDIR(st.st_mode))
        return unlink(path.c_str()) == 0;
    bool ok = true;
    if (DIR* dir = opendir(path.c_str())) {
        while (struct dirent* entry = readdir(dir)) {
            std::string name = entry->d_name;
            if (name == "." || name == "..")
                continue;
            ok = removeTree(path + "/" + name) && ok;
        }
        closedir(dir);
    }
    return rmdir(path.c_str()) == 0 && ok;
}

bool fileExists(const std::string& path)
{
    struct stat st {};
    return stat(path.c_str(), &st) == 0;
}

u64 sdFreeSpace()
{
    FsFileSystem* sd = fsdevGetDeviceFileSystem("sdmc");
    s64 free = 0;
    if (!sd || R_FAILED(fsFsGetFreeSpace(sd, "/", &free)) || free < 0)
        return 0;
    return (u64)free;
}

void requireNotRunning(u64 application_id)
{
    check(pmdmntInitialize(), "Open process manager");
    u64 pid = 0;
    Result rc = pmdmntGetProcessId(&pid, application_id);
    pmdmntExit();
    // pm returns ProcessNotFound (module 15, description 1) when nothing runs.
    require(rc == MAKERESULT(15, 1),
            "This game is running. Close it, and start kaiHEN through a different game.");
}

} // namespace hut
