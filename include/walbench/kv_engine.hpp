#pragma once

#include "walbench/wal_format.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace walbench {

struct RecoveryStats {
    std::size_t replayed_records = 0;
    std::size_t truncated_bytes = 0;
    std::size_t corrupt_records = 0;
};

/**
 * @brief WAL-backed key-value engine with CRC32 framing, crash-recovery replay,
 *        delete tombstones, and segment-aware compaction.
 */
class WalKvEngine {
public:
    WalKvEngine() = default;
    ~WalKvEngine();

    WalKvEngine(const WalKvEngine&) = delete;
    WalKvEngine& operator=(const WalKvEngine&) = delete;

    bool open(const std::filesystem::path& wal_path);
    void close();

    bool put(std::string_view key, std::string_view value);
    bool del(std::string_view key);
    std::optional<std::string> get(std::string_view key) const;

    bool sync();
    bool compact();
    bool rotate_segment();

    std::size_t size() const noexcept { return kv_.size(); }
    const RecoveryStats& recovery_stats() const noexcept { return recovery_stats_; }

private:
    bool replay_file(const std::filesystem::path& p, bool truncate_partial);
    bool append_record(const WalRecord& rec);

    std::filesystem::path wal_path_;
    std::filesystem::path base_segment_path_;
    int fd_ = -1;
    std::unordered_map<std::string, std::string> kv_;
    RecoveryStats recovery_stats_{};
};

}  // namespace walbench
