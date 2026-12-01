// Restoring a backed-up update, and removing an installed one.
//
// Restore writes each archive through an NCM placeholder, registers it, reads
// it back, then sets and commits the content-meta record byte-for-byte and
// finally publishes the new record set to NS. A journal on the SD card lists
// everything created so an interrupted restore can be rolled back.

#include "core/log.hpp"
#include "core/ns_session.hpp"
#include "core/update_backup.hpp"
#include "core/update_internal.hpp"

#include <nlohmann/json.hpp>

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace hut {

using nlohmann::json;
using namespace detail;

namespace {

struct NcmSession
{
    NcmSession() { check(ncmInitialize(), "Open NCM"); }
    ~NcmSession() { ncmExit(); }
};

struct Storage
{
    NcmContentStorage cs {};
    explicit Storage(NcmStorageId id) { check(ncmOpenContentStorage(&cs, id), "Open content storage"); }
    ~Storage() { ncmContentStorageClose(&cs); }
};

struct Database
{
    NcmContentMetaDatabase db {};
    explicit Database(NcmStorageId id) { check(ncmOpenContentMetaDatabase(&db, id), "Open content-meta database"); }
    ~Database() { ncmContentMetaDatabaseClose(&db); }
};

std::string idText(const void* id) { return hex(id, 16); }

bool parseId16(const std::string& text, void* out)
{
    if (text.size() != 32)
        return false;
    u8* bytes = static_cast<u8*>(out);
    for (unsigned i = 0; i < 16; i++)
        bytes[i] = (u8)strtoul(text.substr(i * 2, 2).c_str(), nullptr, 16);
    return true;
}

/// Persistent record of what a restore has created, for rollback.
class Journal
{
  public:
    Journal(u64 application_id, u32 version)
    {
        data = {{"application_id", titleIdString(application_id)},
                {"version", version},
                {"placeholders", json::array()},
                {"registered", json::array()},
                {"meta_set", false},
                {"home_pushed", false}};
        save();
    }
    void addPlaceholder(const NcmPlaceHolderId& ph) { data["placeholders"].push_back(idText(&ph)); save(); }
    void registered(const NcmPlaceHolderId& ph, const NcmContentId& id)
    {
        auto& list = data["placeholders"];
        list.erase(std::remove(list.begin(), list.end(), json(idText(&ph))), list.end());
        data["registered"].push_back(idText(&id));
        save();
    }
    void metaSet() { data["meta_set"] = true; save(); }
    void homePushed() { data["home_pushed"] = true; save(); }
    void finish() { unlink(kJournalPath); }

    json data;

  private:
    void save()
    {
        const std::string text = data.dump(1);
        writeFileVerified(kJournalPath, text.data(), text.size());
    }
};

/// Undoes what `journal` lists. Best effort; logs what it could not undo.
void rollback(const json& journal, const NcmContentMetaKey* key)
{
    log::line("Rolling back restore");
    try {
        Storage storage(NcmStorageId_SdCard);
        for (const auto& text : journal.at("placeholders")) {
            NcmPlaceHolderId ph {};
            if (!parseId16(text.get<std::string>(), &ph))
                continue;
            bool present = false;
            if (R_SUCCEEDED(ncmContentStorageHasPlaceHolder(&storage.cs, &present, &ph)) && present)
                log::result("Delete placeholder", ncmContentStorageDeletePlaceHolder(&storage.cs, &ph));
        }
        if (journal.value("home_pushed", false))
            return; // NS already refers to the update: keep it.
        for (const auto& text : journal.at("registered")) {
            NcmContentId id {};
            if (!parseId16(text.get<std::string>(), &id))
                continue;
            bool present = false;
            if (R_SUCCEEDED(ncmContentStorageHas(&storage.cs, &present, &id)) && present)
                log::result("Delete restored archive", ncmContentStorageDelete(&storage.cs, &id));
        }
        if (journal.value("meta_set", false) && key) {
            Database db(NcmStorageId_SdCard);
            log::result("Remove restored record", ncmContentMetaDatabaseRemove(&db.db, key));
            log::result("Commit record removal", ncmContentMetaDatabaseCommit(&db.db));
        }
    } catch (const std::exception& e) {
        log::line("Rollback incomplete: %s", e.what());
    }
}

std::string hashInstalled(NcmContentStorage* cs, const NcmContentId& id, u64 size, u8* buffer,
                          const Progress& progress, const std::string& phase, const std::string& name,
                          u64 base, u64 total)
{
    Sha256 hash;
    for (u64 offset = 0; offset < size;) {
        progress.throwIfCancelled();
        size_t n = (size_t)std::min<u64>(kChunk, size - offset);
        check(ncmContentStorageReadContentIdFile(cs, buffer, n, &id, offset), "Read installed archive");
        hash.update(buffer, n);
        offset += n;
        progress.update(phase, name, base + offset, total);
    }
    return hash.finish();
}

} // namespace

void restoreUpdate(const UpdateBackup& backup, bool replaceInstalled, const Progress& progress)
{
    log::line("== Restore update %016llx v%u from %s", (unsigned long long)backup.applicationId, backup.version,
              backup.path.c_str());
    require(backup.valid, "This backup is damaged: " + backup.problem);
    const u64 app        = backup.applicationId;
    const MetaRecord rec = loadBackupRecord(backup);

    // 1. Check every file before touching the console.
    verifyBackup(backup, progress);

    // 2. Check what is installed.
    requireNotRunning(app);
    auto rows = listHomeRows(app);
    bool baseInstalled = false;
    const NcmContentMetaKey key = {app | 0x800, backup.version, kMetaPatch, NcmContentInstallType_Full, {0, 0}};
    for (const auto& row : rows) {
        baseInstalled |= row.key.type == kMetaApplication;
        if (row.key.type != kMetaPatch)
            continue;
        if (row.key.id == key.id && row.key.version == key.version)
            throw Error("This update version is already installed.");
        if (!replaceInstalled)
            throw Error("Update " + versionLabel(row.key.version) +
                        " is installed. Choose \"Replace\" to remove it and restore this one.");
    }
    require(baseInstalled, "Install the base game (or insert its game card) before restoring its update.");

    if (std::any_of(rows.begin(), rows.end(), [](const HomeRow& r) { return r.key.type == kMetaPatch; })) {
        removeInstalledUpdate(app, progress);
        rows = listHomeRows(app);
    }

    NcmSession ncm;
    Storage storage(NcmStorageId_SdCard);
    Database database(NcmStorageId_SdCard);

    // 3. No other version of this update may linger in the SD database.
    bool metaPresent = false;
    {
        NcmContentMetaKey keys[16] {};
        s32 total = 0, written = 0;
        check(ncmContentMetaDatabaseList(&database.db, &total, &written, keys, 16, NcmContentMetaType_Patch, key.id,
                                         0, UINT64_MAX, NcmContentInstallType_Full),
              "List SD update records");
        for (s32 i = 0; i < written; i++) {
            if (keys[i].id != key.id)
                continue;
            require(keys[i].version == key.version,
                    "An orphaned update record (" + versionLabel(keys[i].version) + ") is on the microSD card.");
            metaPresent = true;
        }
        if (metaPresent) {
            std::vector<u8> current(kMetaRecordMax);
            u64 size = 0;
            check(ncmContentMetaDatabaseGet(&database.db, &key, &size, current.data(), current.size()),
                  "Read existing record");
            current.resize(size);
            require(current == rec.bytes, "A different record for this update is already on the microSD card.");
        }
    }

    s64 freeBytes = 0;
    check(ncmContentStorageGetFreeSpaceSize(&storage.cs, &freeBytes), "Read microSD free space");
    require(freeBytes > 0 && (u64)freeBytes >= backup.totalSize + 64 * 1024 * 1024ULL,
            "Not enough free space on the microSD card (" + formatBytes(backup.totalSize) + " needed).");

    // 4. Install, journaled.
    Journal journal(app, backup.version);
    std::unique_ptr<u8[]> buffer(new u8[kChunk]);
    try {
        u64 done = 0;
        for (const auto& content : backup.contents) {
            const NcmContentId& id = content.info.content_id;
            bool present           = false;
            check(ncmContentStorageHas(&storage.cs, &present, &id), "Check archive");
            if (present) {
                // Archive already installed (e.g. left by an earlier attempt): keep it if identical.
                std::string digest = hashInstalled(&storage.cs, id, content.size, buffer.get(), progress,
                                                   "Checking installed archive", content.file, done, backup.totalSize);
                require(digest == content.sha256, "An installed archive differs from the backup: " + content.file);
                done += content.size;
                continue;
            }

            NcmPlaceHolderId ph {};
            check(ncmContentStorageGeneratePlaceHolderId(&storage.cs, &ph), "Create placeholder ID");
            journal.addPlaceholder(ph);
            check(ncmContentStorageCreatePlaceHolder(&storage.cs, &id, &ph, (s64)content.size), "Create placeholder");

            FILE* in = fopen((backup.path + "/" + content.file).c_str(), "rb");
            require(in != nullptr, "Couldn't open " + content.file + ".");
            Sha256 hash;
            try {
                for (u64 offset = 0; offset < content.size;) {
                    progress.throwIfCancelled();
                    size_t n = (size_t)std::min<u64>(kChunk, content.size - offset);
                    require(fread(buffer.get(), 1, n, in) == n, "Couldn't read " + content.file + ".");
                    check(ncmContentStorageWritePlaceHolder(&storage.cs, &ph, offset, buffer.get(), n),
                          "Write archive");
                    hash.update(buffer.get(), n);
                    offset += n;
                    progress.update("Restoring update", content.file, done + offset, backup.totalSize);
                }
            } catch (...) {
                fclose(in);
                throw;
            }
            fclose(in);
            require(hash.finish() == content.sha256, content.file + " changed while restoring.");
            check(ncmContentStorageFlushPlaceHolder(&storage.cs), "Flush archive");
            check(ncmContentStorageRegister(&storage.cs, &id, &ph), "Register archive");
            journal.registered(ph, id);

            std::string digest = hashInstalled(&storage.cs, id, content.size, buffer.get(), progress,
                                               "Verifying installed archive", content.file, done, backup.totalSize);
            require(digest == content.sha256, "Verification of the installed " + content.file + " failed.");
            log::line("Restored %s", content.file.c_str());
            done += content.size;
        }

        // 5. Identity comes from the record (its base ID was checked against
        // this game when the backup was loaded) and from every archive
        // matching its SHA-256. The program ID that fs reports for the
        // installed program is only logged: on a Switch 2 console it differs
        // from the game's ID in the top byte (application 01006F8002326000,
        // program 04006F8002326000), and one sample is too few to rely on.
        for (const auto& content : backup.contents) {
            if (content.info.content_type != NcmContentType_Program)
                continue;
            char path[FS_MAX_PATH] = {};
            u64 program = 0;
            Result rc = ncmContentStorageGetPath(&storage.cs, path, sizeof(path), &content.info.content_id);
            if (R_SUCCEEDED(rc))
                rc = fsGetProgramId(&program, path, (FsContentAttributes)(content.info.attr & 15));
            log::line("Program %s: fs program ID %016llx (%s)", content.file.c_str(), (unsigned long long)program,
                      R_SUCCEEDED(rc) ? "ok" : formatResult(rc).c_str());
        }

        // 6. Content-meta record, byte-for-byte.
        progress.update("Committing update record", "", 0, 0);
        if (!metaPresent) {
            journal.metaSet();
            check(ncmContentMetaDatabaseSet(&database.db, &key, rec.bytes.data(), rec.bytes.size()), "Write update record");
            check(ncmContentMetaDatabaseCommit(&database.db), "Commit update record");
        }
        {
            Database reopened(NcmStorageId_SdCard);
            std::vector<u8> back(kMetaRecordMax);
            u64 size = 0;
            check(ncmContentMetaDatabaseGet(&reopened.db, &key, &size, back.data(), back.size()), "Re-read update record");
            back.resize(size);
            require(back == rec.bytes, "The committed update record does not match the backup.");
        }

        // 7. Publish to NS.
        progress.update("Registering update with the system", "", 0, 0);
        std::vector<HomeRow> wanted;
        for (const auto& row : rows)
            if (row.key.type != kMetaPatch)
                wanted.push_back(row);
        HomeRow patchRow {};
        patchRow.key     = key;
        patchRow.storage = NcmStorageId_SdCard;
        wanted.push_back(patchRow);
        std::sort(wanted.begin(), wanted.end(),
                  [](const HomeRow& a, const HomeRow& b) { return a.key.type < b.key.type; });
        pushHomeRows(app, wanted);
        journal.homePushed();
        require(sameRows(listHomeRows(app), wanted), "NS did not accept the update record.");
    } catch (...) {
        rollback(journal.data, &key);
        journal.finish();
        throw;
    }
    journal.finish();

    NsApplicationContentMetaStatus status[16] {};
    s32 count = 0;
    if (R_SUCCEEDED(ns::call("list content status",
                             [&] { return nsListApplicationContentMetaStatus(app, 0, status, 16, &count); })))
        for (s32 i = 0; i < count && i < 16; i++)
            log::line("Status type=0x%02x version=%u storage=%u", status[i].meta_type, status[i].version,
                      status[i].storageID);
    log::line("Restore complete");
}

void removeInstalledUpdate(u64 app, const Progress& progress)
{
    log::line("== Remove update of %016llx", (unsigned long long)app);
    progress.update("Removing installed update", "", 0, 0);
    requireNotRunning(app);
    auto rows = listHomeRows(app);
    std::vector<HomeRow> patches, kept;
    bool base = false;
    for (const auto& row : rows) {
        if (row.key.type == kMetaPatch)
            patches.push_back(row);
        else
            kept.push_back(row);
        base |= row.key.type == kMetaApplication;
    }
    require(!patches.empty(), "This game has no installed update.");
    require(base, "The base game is not installed; delete the software from System Settings instead.");

    NcmSession ncm;
    std::vector<std::vector<NcmContentInfo>> contents;
    for (const auto& patch : patches) {
        try {
            contents.push_back(readMetaRecord((NcmStorageId)patch.storage, patch.key).contents);
        } catch (const std::exception& e) {
            log::line("Update record unreadable (%s); removing the NS record only", e.what());
            contents.emplace_back();
        }
    }

    // NS first, so the system never points at missing content.
    replaceHomeRows(app, kept, rows);
    require(sameRows(listHomeRows(app), kept), "NS did not accept the record change.");

    std::string problems;
    for (size_t i = 0; i < patches.size(); i++) {
        const auto storageId = (NcmStorageId)patches[i].storage;
        try {
            Database db(storageId);
            bool present = false;
            if (R_SUCCEEDED(ncmContentMetaDatabaseHas(&db.db, &present, &patches[i].key)) && present) {
                check(ncmContentMetaDatabaseRemove(&db.db, &patches[i].key), "Remove update record");
                check(ncmContentMetaDatabaseCommit(&db.db), "Commit record removal");
            }
            Storage storage(storageId);
            for (const auto& info : contents[i]) {
                present = false;
                if (R_SUCCEEDED(ncmContentStorageHas(&storage.cs, &present, &info.content_id)) && present)
                    check(ncmContentStorageDelete(&storage.cs, &info.content_id), "Delete update archive");
            }
        } catch (const std::exception& e) {
            problems += e.what();
        }
    }
    require(problems.empty(), "The update was unregistered, but some files remain: " + problems);
    log::line("Update removed");
}

std::string recoverInterruptedRestore()
{
    if (!fileExists(kJournalPath))
        return "";
    log::line("Found an interrupted restore journal");
    std::string message;
    try {
        auto bytes  = readFile(kJournalPath, 1024 * 1024);
        json data   = json::parse(bytes.begin(), bytes.end());
        u64 app     = strtoull(data.at("application_id").get<std::string>().c_str(), nullptr, 16);
        u32 version = data.at("version").get<u32>();
        const NcmContentMetaKey key = {app | 0x800, version, kMetaPatch, NcmContentInstallType_Full, {0, 0}};
        NcmSession ncm;
        rollback(data, &key);
        message = data.value("home_pushed", false)
                      ? "An interrupted restore of " + titleIdString(app) + " had already finished registering. Leftovers were cleaned up."
                      : "An interrupted restore of " + titleIdString(app) + " was rolled back.";
    } catch (const std::exception& e) {
        message = std::string("An interrupted restore could not be rolled back: ") + e.what();
    }
    unlink(kJournalPath);
    return message;
}

} // namespace hut
