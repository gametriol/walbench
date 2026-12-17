#include "walbench/kv_engine.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::filesystem::path temp_wal(const std::string& name) {
    auto p = std::filesystem::temp_directory_path() / ("walbench_" + name + ".wal");
    std::filesystem::remove(p);
    std::filesystem::remove(p.string() + ".0");
    return p;
}

TEST(WalKvBasic, CrudOverwriteAndRecovery) {
    const auto wal = temp_wal("crud");
    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        ASSERT_TRUE(db.put("k1", "v1"));
        ASSERT_TRUE(db.put("k2", "v2"));
        ASSERT_TRUE(db.put("k1", "v1_updated"));
        ASSERT_TRUE(db.del("k2"));
        ASSERT_TRUE(db.sync());

        EXPECT_EQ(db.get("k1"), "v1_updated");
        EXPECT_EQ(db.get("k2"), std::nullopt);
        EXPECT_EQ(db.size(), 1u);
    }

    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        EXPECT_EQ(db.get("k1"), "v1_updated");
        EXPECT_EQ(db.get("k2"), std::nullopt);
        EXPECT_EQ(db.recovery_stats().replayed_records, 4u);
    }
    std::filesystem::remove(wal);
}

TEST(WalKvBasic, EmptyZeroByteLog) {
    const auto wal = temp_wal("empty");
    {
        std::ofstream ofs(wal, std::ios::binary | std::ios::trunc);
    }
    walbench::WalKvEngine db;
    ASSERT_TRUE(db.open(wal));
    EXPECT_EQ(db.size(), 0u);
    EXPECT_EQ(db.recovery_stats().replayed_records, 0u);
    EXPECT_EQ(db.recovery_stats().corrupt_records, 0u);
    std::filesystem::remove(wal);
}

TEST(WalKvBasic, CompactionAcrossRotatedSegment) {
    const auto wal = temp_wal("compact_seg");
    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        ASSERT_TRUE(db.put("alpha", "1"));
        ASSERT_TRUE(db.put("beta", "2"));
        ASSERT_TRUE(db.rotate_segment());
        ASSERT_TRUE(db.del("alpha"));
        ASSERT_TRUE(db.put("gamma", "3"));
        ASSERT_TRUE(db.compact());
    }

    {
        walbench::WalKvEngine db;
        ASSERT_TRUE(db.open(wal));
        EXPECT_EQ(db.get("alpha"), std::nullopt);
        EXPECT_EQ(db.get("beta"), "2");
        EXPECT_EQ(db.get("gamma"), "3");
    }
    std::filesystem::remove(wal);
    std::filesystem::remove(wal.string() + ".0");
}

}  // namespace
