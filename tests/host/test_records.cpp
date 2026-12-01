// Host tests for hut::parsePatchRecord (source/core/records.cpp).
#include "core/records.hpp"
#include "core/log.hpp"
#include "core/util.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Stubs for the parts of util/log that records.cpp links against.
namespace hut {
void check(Result rc, const char* what) { if (R_FAILED(rc)) throw Error(what, rc); }
void require(bool ok, const std::string& message) { if (!ok) throw Error(message); }
std::string hex(const void* data, size_t size)
{
    static const char d[] = "0123456789abcdef";
    std::string out; const u8* p = (const u8*)data;
    for (size_t i = 0; i < size; i++) { out += d[p[i] >> 4]; out += d[p[i] & 15]; }
    return out;
}
std::string formatResult(Result rc) { return std::to_string(rc); }
namespace log {
void line(const char*, ...) {}
void result(const char*, Result) {}
void bytes(const char*, const void*, size_t) {}
}
}

using namespace hut;
static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static const u64 kApp = 0x0100ABCD12340000ULL;

// header(8) + patch extended header(24) + rows(24 each) + trailer
static std::vector<u8> makeRecord(unsigned rows, unsigned trailer, u16 ext = 24, u64 base = kApp, u16 deps = 0,
                                  bool meta = true, bool program = true)
{
    std::vector<u8> r(8 + ext + 24 * rows + trailer, 0);
    u16 count = (u16)rows;
    memcpy(&r[0], &ext, 2);
    memcpy(&r[2], &count, 2);
    memcpy(&r[4], &deps, 2);
    memcpy(&r[8], &base, 8);
    for (unsigned i = 0; i < rows; i++) {
        NcmContentInfo info {};
        memset(info.content_id.c, (int)(i + 1), 16);
        info.size_low     = 0x100000u * (i + 1);
        info.content_type = i == 0 ? (meta ? NcmContentType_Meta : NcmContentType_Data)
                          : i == 1 ? (program ? NcmContentType_Program : NcmContentType_Data)
                                   : NcmContentType_Control;
        memcpy(&r[8 + ext + 24 * i], &info, 24);
    }
    for (unsigned i = 0; i < trailer; i++)
        r[8 + ext + 24 * rows + i] = (u8)(0xA0 + i);
    return r;
}

static bool rejects(const std::vector<u8>& bytes, u64 app = kApp)
{
    try { parsePatchRecord(bytes, app); return false; } catch (const Error&) { return true; }
}

int main()
{
    // Switch 2 layout observed by Game Vault (Mario Kart World patch):
    // 272 bytes, 24-byte extended header, 4 entries, 144-byte trailer.
    auto observed = makeRecord(4, 144);
    EXPECT(observed.size() == 272);
    MetaRecord rec = parsePatchRecord(observed, kApp);
    EXPECT(rec.contentCount == 4);
    EXPECT(rec.contents.size() == 4);
    EXPECT(rec.bytes == observed);               // kept byte-for-byte, trailer included
    EXPECT(contentSize(rec.contents[1]) == 0x200000);
    EXPECT(contentFileName(rec.contents[0]).size() == 32 + 9 && contentFileName(rec.contents[0]).find(".cnmt.nca") == 32);
    EXPECT(contentFileName(rec.contents[1]).find(".nca") == 32);

    EXPECT(!rejects(makeRecord(3, 0)));          // no trailer (Switch 1 style)
    EXPECT(rejects(makeRecord(4, 144), kApp + 0x1000)); // other game
    EXPECT(rejects(makeRecord(4, 0, 16)));        // application-style ext header
    EXPECT(rejects(makeRecord(4, 0, 24, kApp, 1))); // dependencies
    EXPECT(rejects(makeRecord(4, 0, 24, kApp, 0, false))); // no meta archive
    EXPECT(rejects(makeRecord(4, 0, 24, kApp, 0, true, false))); // no program archive
    auto truncated = makeRecord(4, 0); truncated.resize(truncated.size() - 1);
    EXPECT(rejects(truncated));
    auto dup = makeRecord(3, 0); memcpy(&dup[8 + 24 + 48], &dup[8 + 24 + 24], 16); // duplicate content id
    EXPECT(rejects(dup));
    auto empty = makeRecord(3, 0); { NcmContentInfo i; memcpy(&i, &empty[32], 24); i.size_low = 0; i.size_high = 0; memcpy(&empty[32], &i, 24); }
    EXPECT(rejects(empty));
    EXPECT(rejects(std::vector<u8>(4, 0)));      // shorter than a header
    EXPECT(rejects(std::vector<u8>(0x10001, 0))); // larger than NCM's maximum

    // Record rows: order and padding don't matter, keys and storage do.
    HomeRow base {}, patch {}, addon {};
    base.key.id = kApp; base.key.type = 0x80; base.storage = 4;
    patch.key.id = kApp + 0x800; patch.key.type = 0x81; patch.key.version = 0x220000; patch.storage = 4;
    addon.key.id = kApp + 0x112d; addon.key.type = 0x82; addon.storage = 4;
    HomeRow padded = patch; padded.padding[3] = 0x5a;
    EXPECT(sameRows({base, patch, addon}, {addon, base, padded}));
    EXPECT(!sameRows({base, patch, addon}, {base, addon}));   // update still listed vs removed
    HomeRow moved = patch; moved.storage = 5;
    EXPECT(!sameRows({base, patch}, {base, moved}));
    EXPECT(sameRows({}, {}));

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("PASS: patch record parsing (Switch 2 trailer kept, identity/layout/duplicate/size rejections), record row comparison\n");
    return 0;
}
