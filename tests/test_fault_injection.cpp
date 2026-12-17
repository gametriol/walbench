#include "walbench/kv_engine.hpp"
#include "walbench/wal_format.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace {

std::filesystem::path temp_wal(const std::string& name) {
    auto p = std::filesystem::temp_directory_path() / ("walbench_fi_" + name + ".wal");
    std::filesystem::remove(p);
    std::filesystem::remove(p.string() + ".0");
    return p;
}

std::vector<std::uint8_t> read_bytes(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary | std::ios::ate);
    const auto sz = static_cast<std::size_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> out(sz);
    ifs.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(sz));
    return out;
}

void write_bytes(const std::filesystem::path& p, const std::vector<std::uint8_t>& data) {
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

TEST(WalFaultInjection, TruncationAtEveryByteOfFinalRecord) {
    const auto wal = temp_wal("trunc_every_byte");
    std::size_t prefix_size = 0;
    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        ASSERT_TRUE(db.put("committed_1", "val_1"));
        ASSERT_TRUE(db.put("committed_2", "val_2"));
        ASSERT_TRUE(db.sync());
        prefix_size = std::filesystem::file_size(wal);
        ASSERT_TRUE(db.put("inflight_tail", "payload_tail"));
        ASSERT_TRUE(db.sync());
    }

    const auto full_bytes = read_bytes(wal);
    ASSERT_GT(full_bytes.size(), prefix_size);

    for (std::size_t cut = prefix_size + 1; cut < full_bytes.size(); ++cut) {
        std::vector<std::uint8_t> truncated(full_bytes.begin(), full_bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        write_bytes(wal, truncated);

        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        EXPECT_EQ(db.get("committed_1"), "val_1") << "Failed at cut=" << cut;
        EXPECT_EQ(db.get("committed_2"), "val_2") << "Failed at cut=" << cut;
        EXPECT_EQ(db.get("inflight_tail"), std::nullopt) << "Failed at cut=" << cut;
        EXPECT_EQ(std::filesystem::file_size(wal), prefix_size) << "Tail not truncated cleanly at cut=" << cut;
    }

    std::filesystem::remove(wal);
}

TEST(WalFaultInjection, DeterministicSingleBitFlipsRejected) {
    const auto wal = temp_wal("bit_flips");
    std::size_t prefix_size = 0;
    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        ASSERT_TRUE(db.put("safe", "ok"));
        ASSERT_TRUE(db.sync());
        prefix_size = std::filesystem::file_size(wal);
        ASSERT_TRUE(db.put("target_key", "target_value_123456"));
        ASSERT_TRUE(db.sync());
    }

    const auto full_bytes = read_bytes(wal);
    std::mt19937 rng(0xC0FFEE42u);
    std::uniform_int_distribution<std::size_t> pos_dist(prefix_size, full_bytes.size() - 1);
    std::uniform_int_distribution<int> bit_dist(0, 7);

    for (int trial = 0; trial < 32; ++trial) {
        auto corrupted = full_bytes;
        const std::size_t pos = pos_dist(rng);
        const int bit = bit_dist(rng);
        corrupted[pos] ^= static_cast<std::uint8_t>(1u << bit);
        write_bytes(wal, corrupted);

        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        EXPECT_EQ(db.get("safe"), "ok");
        EXPECT_EQ(db.get("target_key"), std::nullopt);
        EXPECT_EQ(db.recovery_stats().corrupt_records, 1u);
    }

    std::filesystem::remove(wal);
}

TEST(WalFaultInjection, StaleTombstoneReplayAndLargeFrameBounds) {
    const auto wal = temp_wal("stale_tombstone_large");
    const std::string big_key(4096, 'K');
    const std::string big_val(65536, 'V');
    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        ASSERT_TRUE(db.del("never_existed"));
        ASSERT_TRUE(db.put(big_key, big_val));
        ASSERT_TRUE(db.sync());
    }

    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        EXPECT_EQ(db.get("never_existed"), std::nullopt);
        EXPECT_EQ(db.get(big_key), big_val);
    }
    std::filesystem::remove(wal);
}

}  // namespace
