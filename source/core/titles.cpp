#include "core/titles.hpp"

#include "core/log.hpp"
#include "core/ns_session.hpp"
#include "core/util.hpp"

#include <cstdlib>
#include <cstring>
#include <memory>

extern "C" {
#include "title_name.h"
}

namespace hut {

namespace {

// The SDK's NsApplicationControlData is too small for some Switch 2 records;
// the system's own local-sharing applet uses 0x36000 bytes.
constexpr size_t kControlSize    = 0x36000;
constexpr size_t kControlMaxSize = 0x80000;
constexpr Result kBufferTooSmall = 0x5010;
constexpr size_t kNacpSize       = 0x4000;

unsigned preferredNacpSlot()
{
    static int slot = -1;
    if (slot >= 0)
        return (unsigned)slot;
    slot = 0;
    u64 code = 0;
    SetLanguage language {};
    if (R_SUCCEEDED(setInitialize())) {
        if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &language))) {
            // SetLanguage order differs from the NACP language-slot order.
            static const u8 slots[] = {2, 0, 3, 4, 7, 6, 14, 12, 8, 10, 11, 13, 1, 9, 5, 14, 13, 15};
            if ((unsigned)language < sizeof(slots))
                slot = slots[language];
        }
        setExit();
    }
    return (unsigned)slot;
}

struct FreeDeleter { void operator()(void* p) const { free(p); } };

} // namespace

bool readControl(u64 id, std::string& name, std::string& displayVersion, std::vector<u8>* icon)
{
    size_t capacity = kControlSize;
    std::unique_ptr<u8, FreeDeleter> buffer((u8*)calloc(1, capacity));
    if (!buffer)
        return false;

    // Try the plain query first, then the Switch 2 Edition control variant.
    struct Attempt { bool modern; u8 flag1, flag2; const char* label; };
    const Attempt attempts[] = {
        {false, 0, 0, "control"},
        {true, 1, 0, "control2 S2 edition"},
        {true, 0, 1, "control2 acd1"},
        {true, 0, 0, "control2"},
    };
    for (const auto& attempt : attempts) {
        for (;;) {
            memset(buffer.get(), 0, capacity);
            u64 actual = 0;
            u32 unused = 0;
            Result rc = ns::call("read control data", [&] {
                return attempt.modern
                    ? nsGetApplicationControlData2(NsApplicationControlSource_Storage, id,
                                                   (NsApplicationControlData*)buffer.get(), capacity,
                                                   attempt.flag1, attempt.flag2, &actual, &unused)
                    : nsGetApplicationControlData(NsApplicationControlSource_Storage, id,
                                                  (NsApplicationControlData*)buffer.get(), capacity, &actual);
            });
            if (rc == kBufferTooSmall && capacity < kControlMaxSize) {
                u8* larger = (u8*)realloc(buffer.release(), kControlMaxSize);
                if (!larger)
                    return false;
                buffer.reset(larger);
                capacity = kControlMaxSize;
                continue;
            }
            if (R_FAILED(rc)) {
                log::line("%016llx %s: 0x%08x", (unsigned long long)id, attempt.label, rc);
                break;
            }
            if (actual < kNacpSize || actual > capacity)
                break;

            char title[0x201] = {};
            LabTitleInfo info {};
            LabTitleResult decoded = labReadTitleName(title, sizeof(title), buffer.get(), actual,
                                                      preferredNacpSlot(), &info);
            if (decoded != LabTitle_Ok) {
                log::line("%016llx %s: name %s", (unsigned long long)id, attempt.label, labTitleResultName(decoded));
                break;
            }
            name = title;
            const NacpStruct* nacp = (const NacpStruct*)buffer.get();
            displayVersion.assign(nacp->display_version, strnlen(nacp->display_version, sizeof(nacp->display_version)));
            if (icon)
                icon->assign(buffer.get() + kNacpSize, buffer.get() + actual);
            return true;
        }
    }
    return false;
}

static void readVersions(Title& title)
{
    title.hasBase = title.hasPatch = false;
    NsApplicationContentMetaStatus statuses[32] {};
    s32 count = 0;
    Result rc = ns::call("list content status", [&] {
        return nsListApplicationContentMetaStatus(title.id, 0, statuses, 32, &count);
    });
    if (R_FAILED(rc)) {
        log::result("List content status", rc);
        count = 0;
    }
    for (s32 i = 0; i < count && i < 32; i++) {
        const auto& s = statuses[i];
        if (s.meta_type == NcmContentMetaType_Application) {
            title.hasBase     = true;
            title.baseStorage = s.storageID;
        } else if (s.meta_type == NcmContentMetaType_Patch) {
            // Keep the newest if more than one is listed.
            if (!title.hasPatch || s.version > title.patchVersion) {
                title.patchVersion = s.version;
                title.patchStorage = s.storageID;
            }
            title.hasPatch = true;
        }
    }

    title.launchKnown = false;
    if (R_SUCCEEDED(avmInitialize())) {
        u32 version = 0;
        rc = avmGetLaunchRequiredVersion(title.id, &version);
        if (R_SUCCEEDED(rc)) {
            title.launchKnown   = true;
            title.launchVersion = version;
        }
        avmExit();
    }
}

void refreshTitle(Title& title)
{
    std::string name, display;
    std::vector<u8> icon;
    if (readControl(title.id, name, display, &icon)) {
        title.name           = name;
        title.displayVersion = display;
        title.icon           = std::move(icon);
    }
    if (title.name.empty())
        title.name = titleIdString(title.id);
    readVersions(title);
}

std::vector<Title> loadTitles()
{
    std::vector<Title> titles;
    for (s32 offset = 0; offset < 4096;) {
        NsApplicationRecord records[64] {};
        s32 count = 0;
        Result rc = ns::call("list application records",
                             [&] { return nsListApplicationRecord(records, 64, offset, &count); });
        if (R_FAILED(rc)) {
            log::result("List application records", rc);
            break;
        }
        for (s32 i = 0; i < count; i++) {
            Title title;
            title.id = records[i].application_id;
            refreshTitle(title);
            titles.push_back(std::move(title));
        }
        if (count < 64)
            break;
        offset += count;
    }
    log::line("Loaded %zu titles", titles.size());
    return titles;
}

} // namespace hut
