#pragma once
// Helpers shared by update_backup.cpp and update_install.cpp.

#include "core/records.hpp"
#include "core/update_backup.hpp"

#include <switch.h>

#include <string>
#include <vector>

namespace hut::detail {

// Game Vault and KaiDump move system content in 1 MiB pieces; larger NCM
// reads crashed on hardware.
constexpr size_t kChunk = 1024 * 1024;
constexpr const char* kManifestFormat = "horizon-update-tool/update-backup";
constexpr int kManifestSchema = 1;
constexpr const char* kJournalPath = "sdmc:/switch/HorizonUpdateTool/restore-journal.json";

struct Sha256
{
    Sha256Context ctx {};
    Sha256() { sha256ContextCreate(&ctx); }
    void update(const void* data, size_t size) { sha256ContextUpdate(&ctx, data, size); }
    std::string finish()
    {
        u8 digest[SHA256_HASH_SIZE];
        sha256ContextGetHash(&ctx, digest);
        return hex(digest, sizeof(digest));
    }
};

std::vector<u8> readFile(const std::string& path, size_t limit);
void writeFileVerified(const std::string& path, const void* data, size_t size);

/// Hashes a file of exactly `expected` bytes, reporting progress.
std::string hashFile(const std::string& path, u64 expected, const Progress& progress,
                     const std::string& phase, u64 base, u64 total);

/// Loads the manifest of a backup folder (never throws; sets valid/problem).
UpdateBackup loadBackup(const std::string& folder);

/// The backup's record, re-validated against its manifest.
MetaRecord loadBackupRecord(const UpdateBackup& backup);

/// True if `path` is a backup folder inside the backup root.
bool insideBackupRoot(const std::string& path);

} // namespace hut::detail
