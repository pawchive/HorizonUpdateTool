#pragma once
// NS application records ("HOME" records: which base/update/DLC versions the
// system considers installed, and where) and NCM content-meta records.
//
// The NS application-manager commands 16 (PushApplicationRecord) and 17
// (ListApplicationRecordContentMeta) and the restore/verify order follow the
// sequence Game Vault uses on Switch 2.

#include <switch.h>

#include <cstdint>
#include <string>
#include <vector>

namespace hut {

constexpr u8 kMetaApplication = NcmContentMetaType_Application; // 0x80
constexpr u8 kMetaPatch       = NcmContentMetaType_Patch;       // 0x81

/// One NS application record row: a content-meta key and its storage.
struct HomeRow
{
    NcmContentMetaKey key;
    u8 storage;
    u8 padding[7];
};
static_assert(sizeof(HomeRow) == 24, "NS application record row ABI");

/// Lists the content-meta rows NS keeps for `application_id`.
std::vector<HomeRow> listHomeRows(u64 application_id);
/// Adds or updates content-meta rows in NS's record for `application_id`.
/// Rows that are not pushed stay in the record.
void pushHomeRows(u64 application_id, const std::vector<HomeRow>& rows);
/// Makes NS's record exactly `rows`: deletes the record, then pushes `rows`.
/// `original` is journaled and pushed back if the push fails.
void replaceHomeRows(u64 application_id, const std::vector<HomeRow>& rows, const std::vector<HomeRow>& original);
/// Puts back a record whose replacement a crash interrupted. Returns a
/// message for the user, or "" when there was nothing to do.
std::string recoverInterruptedRecordChange();
bool sameRows(const std::vector<HomeRow>& a, const std::vector<HomeRow>& b);

/// A content-meta database record for a patch, kept byte-for-byte.
/// Layout: 8-byte header, extended header, then 24-byte NcmContentInfo rows
/// and any trailing data (Switch 2 records can carry an opaque trailer).
struct MetaRecord
{
    std::vector<u8> bytes;
    u16 extendedHeaderSize = 0;
    u16 contentCount       = 0;
    u16 metaCount          = 0;
    std::vector<NcmContentInfo> contents;

    u32 contentsOffset() const { return 8u + extendedHeaderSize; }
};

constexpr size_t kMetaRecordMax = 0x10000;

/// Reads the record for `key` from `storage`, cross-checked against NCM's
/// own content list. Throws on any inconsistency.
MetaRecord readMetaRecord(NcmStorageId storage, const NcmContentMetaKey& key);
/// Parses and validates a patch record for `application_id`.
MetaRecord parsePatchRecord(const std::vector<u8>& bytes, u64 application_id);

u64 contentSize(const NcmContentInfo& info);
std::string contentFileName(const NcmContentInfo& info); // "<id>.nca" / "<id>.cnmt.nca"
/// "microSD card", or "Storage N" for an ID this app doesn't know.
std::string storageName(u8 storage);

} // namespace hut
