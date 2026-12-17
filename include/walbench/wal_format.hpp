#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace walbench {

inline constexpr std::uint32_t kWalMagic = 0x314C4157u;  // "WAL1" little-endian
inline constexpr std::uint8_t kWalVersion = 1;
inline constexpr std::size_t kWalHeaderSize = 16;
inline constexpr std::size_t kWalTrailerSize = 4;  // CRC32
inline constexpr std::size_t kMaxKeyBytes = 64u * 1024u;
inline constexpr std::size_t kMaxValueBytes = 1024u * 1024u;

enum class WalOp : std::uint8_t {
    Put = 1,
    Delete = 2,
};

struct WalRecord {
    WalOp op = WalOp::Put;
    std::string key;
    std::string value;
};

enum class DecodeStatus {
    Ok,
    Eof,
    PartialTail,
    Corrupt,
};

struct DecodeResult {
    DecodeStatus status = DecodeStatus::Eof;
    std::size_t bytes_consumed = 0;
    WalRecord record;
};

std::vector<std::uint8_t> encode_record(const WalRecord& rec);
DecodeResult decode_record(std::span<const std::uint8_t> buf);

}  // namespace walbench
