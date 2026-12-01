#include "core/update_backup.hpp"

#include "core/log.hpp"
#include "core/update_internal.hpp"

#include <nlohmann/json.hpp>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace hut {

using nlohmann::json;

namespace detail {

std::vector<u8> readFile(const std::string& path, size_t limit)
{
    FILE* f = fopen(path.c_str(), "rb");
    require(f != nullptr, "Couldn't open " + path + ".");
    std::vector<u8> data;
    u8 buffer[16384];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0) {
        if (data.size() + n > limit) {
            fclose(f);
            throw Error(path + " is larger than expected.");
        }
        data.insert(data.end(), buffer, buffer + n);
    }
    bool failed = ferror(f);
    fclose(f);
    require(!failed, "Couldn't read " + path + ".");
    return data;
}

void writeFileVerified(const std::string& path, const void* data, size_t size)
{
    FILE* f = fopen(path.c_str(), "wb");
    require(f != nullptr, "Couldn't create " + path + ".");
    bool good = fwrite(data, 1, size, f) == size;
    good = fflush(f) == 0 && good;
    good = fsync(fileno(f)) == 0 && good;
    good = fclose(f) == 0 && good;
    require(good, "Couldn't write " + path + ".");
    auto back = readFile(path, size);
    require(back.size() == size && (size == 0 || std::memcmp(back.data(), data, size) == 0),
            "Readback of " + path + " did not match.");
}

std::string hashFile(const std::string& path, u64 expected, const Progress& progress,
                     const std::string& phase, u64 base, u64 total)
{
    FILE* f = fopen(path.c_str(), "rb");
    require(f != nullptr, "Missing backup file " + path + ".");
    std::unique_ptr<u8[]> buffer(new u8[kChunk]);
    Sha256 hash;
    u64 done = 0;
    const std::string name = path.substr(path.rfind('/') + 1);
    size_t n;
    while ((n = fread(buffer.get(), 1, kChunk, f)) > 0) {
        progress.throwIfCancelled();
        if (done + n > expected) {
            fclose(f);
            throw Error(name + " is larger than its manifest says.");
        }
        hash.update(buffer.get(), n);
        done += n;
        progress.update(phase, name, base + done, total);
    }
    bool failed = ferror(f);
    fclose(f);
    require(!failed, "Couldn't read " + name + ".");
    require(done == expected, name + " is smaller than its manifest says.");
    return hash.finish();
}

bool insideBackupRoot(const std::string& path)
{
    const std::string root = std::string(kBackupRoot) + "/";
    if (path.compare(0, root.size(), root) != 0 || path.find("..") != std::string::npos)
        return false;
    // <root>/<TitleID>/<folder>
    std::string rest = path.substr(root.size());
    size_t slash = rest.find('/');
    return slash == 16 && rest.size() > 17 && rest.find('/', 17) == std::string::npos;
}

static bool parseId(const std::string& text, u64& out)
{
    if (text.size() != 16 || text.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    out = strtoull(text.c_str(), nullptr, 16);
    return true;
}

static bool parseContentId(const std::string& text, NcmContentId& out)
{
    if (text.size() != 32 || text.find_first_not_of("0123456789abcdef") != std::string::npos)
        return false;
    for (unsigned i = 0; i < 16; i++)
        out.c[i] = (u8)strtoul(text.substr(i * 2, 2).c_str(), nullptr, 16);
    return true;
}

UpdateBackup loadBackup(const std::string& folder)
{
    UpdateBackup b;
    b.path = folder;
    try {
        auto bytes = readFile(folder + "/manifest.json", 1024 * 1024);
        json m     = json::parse(bytes.begin(), bytes.end());
        require(m.value("format", "") == kManifestFormat, "Not a Horizon Update Tool backup.");
        require(m.value("schema", 0) == kManifestSchema, "Backup was made by a newer version of this app.");
        require(parseId(m.at("application_id").get<std::string>(), b.applicationId), "Bad application ID.");
        b.version        = m.at("version").get<u32>();
        b.name           = m.value("name", "");
        b.displayVersion = m.value("display_version", "");
        b.created        = m.value("created", "");
        b.sourceStorage  = m.value("source_storage", 0);
        const json& record = m.at("record");
        b.recordFile   = record.at("file").get<std::string>();
        b.recordSize   = record.at("size").get<u64>();
        b.recordSha256 = record.at("sha256").get<std::string>();
        require(b.recordFile == "record.bin", "Bad record file name.");
        for (const json& c : m.at("contents")) {
            BackupContent content;
            require(parseContentId(c.at("id").get<std::string>(), content.info.content_id), "Bad content ID.");
            content.size   = c.at("size").get<u64>();
            content.sha256 = c.at("sha256").get<std::string>();
            content.file   = c.at("file").get<std::string>();
            content.info.content_type = c.at("type").get<u8>();
            content.info.attr         = c.value("attr", 0);
            ncmU64ToContentInfoSize(content.size, &content.info);
            require(content.file == contentFileName(content.info), "Bad archive file name.");
            b.totalSize += content.size;
            b.contents.push_back(content);
        }
        require(!b.contents.empty(), "The backup lists no archives.");
        require(folder.find("/" + titleIdString(b.applicationId) + "/") != std::string::npos,
                "The backup is in another game's folder.");
        b.valid = true;
    } catch (const std::exception& e) {
        b.valid   = false;
        b.problem = e.what();
    }
    return b;
}

MetaRecord loadBackupRecord(const UpdateBackup& backup)
{
    auto bytes = readFile(backup.path + "/" + backup.recordFile, kMetaRecordMax);
    require(bytes.size() == backup.recordSize, "The backed-up update record has the wrong size.");
    Sha256 hash;
    hash.update(bytes.data(), bytes.size());
    require(hash.finish() == backup.recordSha256, "The backed-up update record is damaged.");
    MetaRecord record = parsePatchRecord(bytes, backup.applicationId);
    require(record.contents.size() == backup.contents.size(), "Manifest and update record disagree.");
    for (const auto& content : backup.contents) {
        unsigned matches = 0;
        for (const auto& info : record.contents)
            matches += std::memcmp(&info.content_id, &content.info.content_id, sizeof(NcmContentId)) == 0 &&
                       contentSize(info) == content.size && info.content_type == content.info.content_type;
        require(matches == 1, "Manifest and update record disagree.");
    }
    return record;
}

} // namespace detail

using namespace detail;

std::vector<UpdateBackup> listBackups()
{
    std::vector<UpdateBackup> out;
    DIR* root = opendir(kBackupRoot);
    if (!root)
        return out;
    while (struct dirent* game = readdir(root)) {
        std::string id = game->d_name;
        if (id.size() != 16)
            continue;
        std::string gameDir = std::string(kBackupRoot) + "/" + id;
        DIR* dir = opendir(gameDir.c_str());
        if (!dir)
            continue;
        while (struct dirent* entry = readdir(dir)) {
            std::string name = entry->d_name;
            if (name == "." || name == ".." || name[0] == '.')
                continue; // ".partial-*" folders are unfinished backups
            out.push_back(loadBackup(gameDir + "/" + name));
        }
        closedir(dir);
    }
    closedir(root);
    std::sort(out.begin(), out.end(), [](const UpdateBackup& a, const UpdateBackup& b) {
        return a.created != b.created ? a.created > b.created : a.path > b.path;
    });
    return out;
}

std::vector<UpdateBackup> listBackups(u64 application_id)
{
    auto all = listBackups();
    std::vector<UpdateBackup> out;
    for (auto& b : all)
        if (b.applicationId == application_id ||
            (!b.valid && b.path.find("/" + titleIdString(application_id) + "/") != std::string::npos))
            out.push_back(std::move(b));
    return out;
}

UpdateBackup backupUpdate(const Title& title, const Progress& progress)
{
    log::line("== Backup update of %016llx", (unsigned long long)title.id);
    progress.update("Reading update record", "", 0, 0);

    // Locate the installed update through NS's own records.
    auto before = listHomeRows(title.id);
    const HomeRow* patch = nullptr;
    for (const auto& row : before)
        if (row.key.type == kMetaPatch) {
            require(patch == nullptr, "More than one update record is installed; refusing to guess.");
            patch = &row;
        }
    require(patch != nullptr, "This game has no installed update to back up.");
    require(patch->key.id == title.patchId(), "The installed update has an unexpected ID.");
    const NcmContentMetaKey key = patch->key;
    const auto storage          = (NcmStorageId)patch->storage;
    require(storage == NcmStorageId_SdCard || storage == NcmStorageId_BuiltInUser || storage == NcmStorageId_GameCard,
            "The update is on an unsupported storage.");

    check(ncmInitialize(), "Open NCM");
    struct NcmGuard { ~NcmGuard() { ncmExit(); } } ncmGuard;

    MetaRecord record = readMetaRecord(storage, key);
    u64 total = 0;
    for (const auto& info : record.contents)
        total += contentSize(info);
    require(sdFreeSpace() >= total + 64 * 1024 * 1024ULL,
            "Not enough free space on the microSD card (" + formatBytes(total) + " needed).");

    const std::string gameDir = std::string(kBackupRoot) + "/" + titleIdString(title.id);
    const std::string folderName = "v" + std::to_string(key.version) + "_" + timestampCompact();
    const std::string partial    = gameDir + "/.partial-" + folderName;
    const std::string finalPath  = gameDir + "/" + folderName;
    makeDirectories(gameDir);
    // Unfinished backups from a crash or power loss are useless: clear them.
    if (DIR* dir = opendir(gameDir.c_str())) {
        std::vector<std::string> stale;
        while (struct dirent* entry = readdir(dir))
            if (strncmp(entry->d_name, ".partial-", 9) == 0)
                stale.push_back(gameDir + "/" + entry->d_name);
        closedir(dir);
        for (const auto& path : stale)
            removeTree(path);
    }
    require(mkdir(partial.c_str(), 0777) == 0, "Couldn't create the backup folder.");

    try {
        NcmContentStorage cs {};
        check(ncmOpenContentStorage(&cs, storage), "Open update storage");
        struct StorageGuard { NcmContentStorage* cs; ~StorageGuard() { ncmContentStorageClose(cs); } } sg {&cs};

        std::unique_ptr<u8[]> buffer(new u8[kChunk]);
        json contents = json::array();
        u64 done      = 0;
        for (const auto& info : record.contents) {
            const u64 size         = contentSize(info);
            const std::string name = contentFileName(info);
            s64 actual             = 0;
            check(ncmContentStorageGetSizeFromContentId(&cs, &actual, &info.content_id), "Read archive size");
            require(actual >= 0 && (u64)actual == size, "Archive " + name + " has an unexpected size.");

            log::line("Copying %s (%llu bytes)", name.c_str(), (unsigned long long)size);
            const std::string file = partial + "/" + name;
            FILE* out              = fopen(file.c_str(), "wb");
            require(out != nullptr, "Couldn't create " + name + ".");
            Sha256 hash;
            try {
                for (u64 offset = 0; offset < size;) {
                    progress.throwIfCancelled();
                    size_t n = (size_t)std::min<u64>(kChunk, size - offset);
                    check(ncmContentStorageReadContentIdFile(&cs, buffer.get(), n, &info.content_id, offset),
                          "Read update archive");
                    require(fwrite(buffer.get(), 1, n, out) == n, "Couldn't write " + name + " (is the SD card full?).");
                    hash.update(buffer.get(), n);
                    offset += n;
                    if (offset == n || offset % (64 * 1024 * 1024) == 0)
                        log::line("  %llu MiB copied", (unsigned long long)(offset >> 20));
                    progress.update("Backing up update", name, done + offset, total);
                }
            } catch (...) {
                fclose(out);
                throw;
            }
            bool good = fflush(out) == 0;
            good      = fsync(fileno(out)) == 0 && good;
            good      = fclose(out) == 0 && good;
            require(good, "Couldn't finish writing " + name + ".");
            const std::string digest = hash.finish();

            // Read the copy back from the SD card before trusting it.
            const std::string back = hashFile(file, size, progress, "Verifying copy", done, total);
            require(back == digest, "Verification of " + name + " failed; the SD card may be faulty.");
            log::line("Archive %s type=%u size=%llu sha256=%s", name.c_str(), info.content_type,
                      (unsigned long long)size, digest.c_str());

            contents.push_back({{"id", hex(&info.content_id, 16)},
                                {"type", info.content_type},
                                {"attr", info.attr},
                                {"size", size},
                                {"file", name},
                                {"sha256", digest}});
            done += size;
        }

        // The record and NS's view must not have changed while copying.
        MetaRecord after = readMetaRecord(storage, key);
        require(after.bytes == record.bytes, "The update record changed during the backup.");
        require(sameRows(listHomeRows(title.id), before), "The installed software changed during the backup.");

        writeFileVerified(partial + "/record.bin", record.bytes.data(), record.bytes.size());
        Sha256 recordHash;
        recordHash.update(record.bytes.data(), record.bytes.size());
        if (!title.icon.empty())
            writeFileVerified(partial + "/icon.jpg", title.icon.data(), title.icon.size());

        json manifest = {
            {"format", kManifestFormat},
            {"schema", kManifestSchema},
            {"tool_version", APP_VERSION},
            {"application_id", titleIdString(title.id)},
            {"patch_id", titleIdString(key.id)},
            {"version", key.version},
            {"display_version", title.displayVersion},
            {"name", title.name},
            {"created", timestamp()},
            {"source_storage", (int)storage},
            {"record", {{"file", "record.bin"}, {"size", record.bytes.size()}, {"sha256", recordHash.finish()}}},
            {"contents", contents},
        };
        const std::string text = manifest.dump(2);
        writeFileVerified(partial + "/manifest.json", text.data(), text.size());
        require(rename(partial.c_str(), finalPath.c_str()) == 0, "Couldn't finalize the backup folder.");
    } catch (...) {
        removeTree(partial);
        throw;
    }

    log::line("Backup complete: %s", finalPath.c_str());
    UpdateBackup result = loadBackup(finalPath);
    require(result.valid, "The finished backup could not be read back: " + result.problem);
    return result;
}

void verifyBackup(const UpdateBackup& backup, const Progress& progress)
{
    require(backup.valid, "This backup is damaged: " + backup.problem);
    loadBackupRecord(backup);
    u64 done = 0;
    for (const auto& content : backup.contents) {
        const std::string digest = hashFile(backup.path + "/" + content.file, content.size, progress,
                                            "Verifying backup", done, backup.totalSize);
        require(digest == content.sha256, content.file + " is damaged (hash mismatch).");
        done += content.size;
    }
}

void deleteBackup(const UpdateBackup& backup)
{
    require(insideBackupRoot(backup.path), "Refusing to delete a folder outside the backup folder.");
    log::line("Deleting backup %s", backup.path.c_str());
    require(removeTree(backup.path), "Some files of the backup could not be deleted.");
    // Remove the game folder too if it is now empty.
    std::string gameDir = backup.path.substr(0, backup.path.rfind('/'));
    rmdir(gameDir.c_str());
}

} // namespace hut
