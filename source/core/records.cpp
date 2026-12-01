#include "core/records.hpp"

#include "core/log.hpp"
#include "core/ns_session.hpp"
#include "core/util.hpp"

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace hut {

namespace {

struct MetaDatabase
{
    NcmContentMetaDatabase db {};
    explicit MetaDatabase(NcmStorageId storage)
    {
        check(ncmOpenContentMetaDatabase(&db, storage), "Open content-meta database");
    }
    ~MetaDatabase() { ncmContentMetaDatabaseClose(&db); }
};

} // namespace

std::vector<HomeRow> listHomeRows(u64 application_id)
{
    ns::ApplicationManager manager;
    std::vector<HomeRow> rows;
    for (u64 offset = 0; offset < 256; offset += 16) {
        HomeRow page[16] {};
        s32 count = 0;
        const struct { u64 offset, application_id; } in = {offset, application_id};
        check(serviceDispatchInOut(&manager.s, 17, in, count,
                                   .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
                                   .buffers      = {{page, sizeof(page)}}),
              "List application record content");
        require(count >= 0 && count <= 16, "NS returned an invalid record count.");
        rows.insert(rows.end(), page, page + count);
        if (count < 16)
            break;
    }
    for (const auto& row : rows)
        log::line("HOME %016llx type=0x%02x version=%u storage=%u", (unsigned long long)row.key.id,
                  row.key.type, row.key.version, row.storage);
    return rows;
}

void pushHomeRows(u64 application_id, const std::vector<HomeRow>& rows)
{
    ns::ApplicationManager manager;
    // Event 3: the record changed because content was installed or removed.
    const struct { u8 event, padding[7]; u64 application_id; } in = {3, {}, application_id};
    check(serviceDispatchIn(&manager.s, 16, in,
                            .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_In},
                            .buffers      = {{rows.data(), rows.size() * sizeof(HomeRow)}}),
          "Push application record");
}

namespace {

// While NS's record is deleted and re-pushed, its old rows are kept here so
// that a crash or power loss in between can be undone at the next start.
const char* const kRecordJournal = "sdmc:/switch/HorizonUpdateTool/record-journal.bin";
constexpr u64 kRecordJournalMagic = 0x314c4e524a524855ULL; // "HURJRNL1"

struct RecordJournalHeader
{
    u64 magic;
    u64 application_id;
    u32 count;
    u32 reserved;
};

void writeRecordJournal(u64 application_id, const std::vector<HomeRow>& rows)
{
    FILE* f = fopen(kRecordJournal, "wb");
    require(f != nullptr, "Couldn't create the record journal.");
    const RecordJournalHeader header = {kRecordJournalMagic, application_id, (u32)rows.size(), 0};
    bool good = fwrite(&header, sizeof(header), 1, f) == 1;
    good = (rows.empty() || fwrite(rows.data(), sizeof(HomeRow), rows.size(), f) == rows.size()) && good;
    good = fflush(f) == 0 && good;
    good = fsync(fileno(f)) == 0 && good;
    good = fclose(f) == 0 && good;
    require(good, "Couldn't write the record journal.");
}

void deleteHomeRecord(u64 application_id)
{
    ns::ApplicationManager manager;
    check(serviceDispatchIn(&manager.s, 27, application_id), "Delete application record");
}

} // namespace

void replaceHomeRows(u64 application_id, const std::vector<HomeRow>& rows, const std::vector<HomeRow>& original)
{
    // PushApplicationRecord only adds or updates rows, so removing one takes
    // DeleteApplicationRecord followed by a push of the rows to keep.
    writeRecordJournal(application_id, original);
    deleteHomeRecord(application_id);
    try {
        pushHomeRows(application_id, rows);
    } catch (const std::exception& e) {
        log::line("Push failed (%s); putting the original record back", e.what());
        try {
            pushHomeRows(application_id, original);
        } catch (const std::exception& again) {
            log::line("Could not put the original record back: %s", again.what());
            throw; // keep the journal so the next start retries
        }
        unlink(kRecordJournal);
        throw;
    }
    unlink(kRecordJournal);
}

std::string recoverInterruptedRecordChange()
{
    FILE* f = fopen(kRecordJournal, "rb");
    if (!f)
        return "";
    log::line("Found an interrupted record change journal");
    RecordJournalHeader header {};
    std::vector<HomeRow> rows;
    bool good = fread(&header, sizeof(header), 1, f) == 1 && header.magic == kRecordJournalMagic &&
                header.count <= 256;
    if (good) {
        rows.resize(header.count);
        good = header.count == 0 || fread(rows.data(), sizeof(HomeRow), rows.size(), f) == rows.size();
    }
    fclose(f);
    if (!good) {
        log::line("Record journal is unreadable; removing it");
        unlink(kRecordJournal);
        return "";
    }
    try {
        if (listHomeRows(header.application_id).empty() && !rows.empty()) {
            pushHomeRows(header.application_id, rows);
            log::line("Put back the record of %016llx", (unsigned long long)header.application_id);
            unlink(kRecordJournal);
            return "A record change was interrupted last time. The game's entry was put back as it was.";
        }
    } catch (const std::exception& e) {
        return std::string("A record change was interrupted, and putting it back failed: ") + e.what() +
               "\n\nThe app will try again at the next start.";
    }
    unlink(kRecordJournal);
    return "";
}

bool sameRows(const std::vector<HomeRow>& a, const std::vector<HomeRow>& b)
{
    if (a.size() != b.size())
        return false;
    // Compare the key and storage only; NS need not zero the padding.
    auto clean = [](std::vector<HomeRow> rows) {
        for (auto& row : rows)
            std::memset(row.padding, 0, sizeof(row.padding));
        std::sort(rows.begin(), rows.end(), [](const HomeRow& x, const HomeRow& y) {
            return std::memcmp(&x, &y, sizeof(HomeRow)) < 0;
        });
        return rows;
    };
    auto sa = clean(a), sb = clean(b);
    return sa.empty() || std::memcmp(sa.data(), sb.data(), sa.size() * sizeof(HomeRow)) == 0;
}

u64 contentSize(const NcmContentInfo& info)
{
    u64 size = 0;
    ncmContentInfoSizeToU64(&info, &size);
    return size;
}

std::string contentFileName(const NcmContentInfo& info)
{
    return hex(&info.content_id, sizeof(info.content_id)) +
           (info.content_type == NcmContentType_Meta ? ".cnmt.nca" : ".nca");
}

std::string storageName(u8 storage)
{
    switch (storage) {
        case NcmStorageId_None: return "Not installed"; // e.g. update kept, software deleted
        case NcmStorageId_GameCard: return "Game card";
        case NcmStorageId_BuiltInUser: return "System memory";
        case NcmStorageId_SdCard: return "microSD card";
        case NcmStorageId_BuiltInSystem: return "System";
        default: return "Storage " + std::to_string(storage);
    }
}

MetaRecord parsePatchRecord(const std::vector<u8>& bytes, u64 application_id)
{
    require(bytes.size() >= 8 && bytes.size() <= kMetaRecordMax, "The update record has an invalid size.");
    MetaRecord record;
    record.bytes = bytes;
    std::memcpy(&record.extendedHeaderSize, bytes.data() + 0, 2);
    std::memcpy(&record.contentCount, bytes.data() + 2, 2);
    std::memcpy(&record.metaCount, bytes.data() + 4, 2);

    // Patch extended header: application ID, required system version,
    // extended-data size, reserved. Anything after the content rows is kept
    // verbatim and never reinterpreted.
    require(record.extendedHeaderSize == 24, "Unexpected update record layout.");
    require(record.metaCount == 0, "Update records with dependencies are not supported.");
    require(record.contentCount > 0 && record.contentCount <= 64, "Unexpected update content count.");
    const u32 start = record.contentsOffset();
    require(start + 24u * record.contentCount <= bytes.size(), "The update record is truncated.");

    u64 base = 0;
    std::memcpy(&base, bytes.data() + 8, 8);
    require(base == application_id, "The update record belongs to another game.");

    unsigned metas = 0, programs = 0;
    for (u16 i = 0; i < record.contentCount; i++) {
        NcmContentInfo info {};
        std::memcpy(&info, bytes.data() + start + 24u * i, sizeof(info));
        require(contentSize(info) > 0, "The update lists an empty archive.");
        require(info.content_type <= NcmContentType_DeltaFragment, "The update lists an unknown archive type.");
        for (const auto& other : record.contents)
            require(std::memcmp(&other.content_id, &info.content_id, sizeof(info.content_id)) != 0,
                    "The update lists an archive twice.");
        metas += info.content_type == NcmContentType_Meta;
        programs += info.content_type == NcmContentType_Program;
        record.contents.push_back(info);
    }
    require(metas == 1, "The update must have exactly one metadata archive.");
    require(programs >= 1, "The update has no program archive.");
    return record;
}

MetaRecord readMetaRecord(NcmStorageId storage, const NcmContentMetaKey& key)
{
    MetaDatabase db(storage);
    std::vector<u8> buffer(kMetaRecordMax);
    u64 size = 0;
    check(ncmContentMetaDatabaseGet(&db.db, &key, &size, buffer.data(), buffer.size()), "Read update record");
    require(size >= 8 && size <= buffer.size(), "The update record has an invalid size.");
    buffer.resize(size);
    log::bytes("Update record head", buffer.data(), std::min<size_t>(size, 64));

    MetaRecord record = parsePatchRecord(buffer, key.id & ~u64(0xfff));

    // NCM's own content list must match the record exactly.
    std::vector<NcmContentInfo> listed(record.contentCount + 1);
    s32 count = 0;
    check(ncmContentMetaDatabaseListContentInfo(&db.db, &count, listed.data(), (s32)listed.size(), &key, 0),
          "List update archives");
    require(count == record.contentCount, "NCM's archive list differs from the update record.");
    for (const auto& info : record.contents) {
        unsigned matches = 0;
        for (s32 i = 0; i < count; i++)
            matches += std::memcmp(&listed[i], &info, sizeof(info)) == 0;
        require(matches == 1, "NCM's archive list differs from the update record.");
    }
    log::line("Update record %016llx v%u: %u bytes, %u archives, trailer %u bytes", (unsigned long long)key.id,
              key.version, (unsigned)size, record.contentCount,
              (unsigned)(size - record.contentsOffset() - 24u * record.contentCount));
    return record;
}

} // namespace hut
