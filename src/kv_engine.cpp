#include "walbench/kv_engine.hpp"

#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace walbench {

namespace {

bool write_all(int fd, std::span<const std::uint8_t> data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t n = ::write(fd, data.data() + offset, data.size() - offset);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        offset += static_cast<std::size_t>(n);
    }
    return true;
}

}  // namespace

WalKvEngine::~WalKvEngine() {
    close();
}

void WalKvEngine::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool WalKvEngine::open(const std::filesystem::path& wal_path) {
    close();
    wal_path_ = wal_path;
    base_segment_path_ = wal_path.string() + ".0";
    kv_.clear();
    recovery_stats_ = RecoveryStats{};

    if (wal_path_.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(wal_path_.parent_path(), ec);
    }

    if (std::filesystem::exists(base_segment_path_)) {
        if (!replay_file(base_segment_path_, false)) {
            return false;
        }
    }

    if (std::filesystem::exists(wal_path_)) {
        if (!replay_file(wal_path_, true)) {
            return false;
        }
    }

    fd_ = ::open(wal_path_.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    return fd_ >= 0;
}

bool WalKvEngine::replay_file(const std::filesystem::path& p, bool truncate_partial) {
    std::ifstream ifs(p, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) {
        return false;
    }
    const std::streamsize raw_size = ifs.tellg();
    if (raw_size <= 0) {
        return true;
    }
    ifs.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(raw_size));
    if (!ifs.read(reinterpret_cast<char*>(buf.data()), raw_size)) {
        return false;
    }
    ifs.close();

    std::size_t offset = 0;
    while (offset < buf.size()) {
        const auto res = decode_record(
            std::span<const std::uint8_t>(buf.data() + offset, buf.size() - offset));
        if (res.status == DecodeStatus::Ok) {
            if (res.record.op == WalOp::Put) {
                kv_[res.record.key] = res.record.value;
            } else {
                kv_.erase(res.record.key);
            }
            offset += res.bytes_consumed;
            recovery_stats_.replayed_records++;
        } else if (res.status == DecodeStatus::PartialTail) {
            if (truncate_partial) {
                std::error_code ec;
                std::filesystem::resize_file(p, offset, ec);
                recovery_stats_.truncated_bytes += (buf.size() - offset);
            }
            break;
        } else if (res.status == DecodeStatus::Corrupt) {
            recovery_stats_.corrupt_records++;
            if (truncate_partial) {
                std::error_code ec;
                std::filesystem::resize_file(p, offset, ec);
                recovery_stats_.truncated_bytes += (buf.size() - offset);
            }
            break;
        } else {
            break;
        }
    }
    return true;
}

bool WalKvEngine::append_record(const WalRecord& rec) {
    if (fd_ < 0) return false;
    if (rec.key.size() > kMaxKeyBytes || rec.value.size() > kMaxValueBytes) {
        return false;
    }
    const auto encoded = encode_record(rec);
    return write_all(fd_, encoded);
}

bool WalKvEngine::put(std::string_view key, std::string_view value) {
    WalRecord rec{WalOp::Put, std::string(key), std::string(value)};
    if (!append_record(rec)) {
        return false;
    }
    kv_[rec.key] = std::move(rec.value);
    return true;
}

bool WalKvEngine::del(std::string_view key) {
    WalRecord rec{WalOp::Delete, std::string(key), {}};
    if (!append_record(rec)) {
        return false;
    }
    kv_.erase(rec.key);
    return true;
}

std::optional<std::string> WalKvEngine::get(std::string_view key) const {
    auto it = kv_.find(std::string(key));
    if (it == kv_.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool WalKvEngine::sync() {
    if (fd_ < 0) return false;
    return ::fsync(fd_) == 0;
}

bool WalKvEngine::rotate_segment() {
    if (fd_ < 0) return false;
    sync();
    close();
    std::error_code ec;
    std::filesystem::rename(wal_path_, base_segment_path_, ec);
    if (ec) return false;
    fd_ = ::open(wal_path_.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    return fd_ >= 0;
}

bool WalKvEngine::compact() {
    if (fd_ < 0) return false;
    sync();
    close();

    const std::filesystem::path tmp_path = wal_path_.string() + ".compact.tmp";
    const int tmp_fd = ::open(tmp_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (tmp_fd < 0) {
        return false;
    }

    for (const auto& [k, v] : kv_) {
        const auto encoded = encode_record(WalRecord{WalOp::Put, k, v});
        if (!write_all(tmp_fd, encoded)) {
            ::close(tmp_fd);
            return false;
        }
    }
    ::fsync(tmp_fd);
    ::close(tmp_fd);

    std::error_code ec;
    if (std::filesystem::exists(base_segment_path_)) {
        std::filesystem::remove(base_segment_path_, ec);
    }
    std::filesystem::rename(tmp_path, wal_path_, ec);
    if (ec) {
        return false;
    }

    fd_ = ::open(wal_path_.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    return fd_ >= 0;
}

}  // namespace walbench
