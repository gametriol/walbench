#include "walbench/wal_format.hpp"
#include "walbench/crc32.hpp"

#include <cstring>

namespace walbench {

namespace {

void write_le16(std::uint8_t* p, std::uint16_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v & 0xFFu);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
}

void write_le32(std::uint8_t* p, std::uint32_t v) noexcept {
    p[0] = static_cast<std::uint8_t>(v & 0xFFu);
    p[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
}

std::uint32_t read_le32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

}  // namespace

std::vector<std::uint8_t> encode_record(const WalRecord& rec) {
    const std::uint32_t klen = static_cast<std::uint32_t>(rec.key.size());
    const std::uint32_t vlen = (rec.op == WalOp::Delete)
                                   ? 0u
                                   : static_cast<std::uint32_t>(rec.value.size());

    std::vector<std::uint8_t> out(kWalHeaderSize + klen + vlen + kWalTrailerSize);
    write_le32(out.data(), kWalMagic);
    out[4] = kWalVersion;
    out[5] = static_cast<std::uint8_t>(rec.op);
    write_le16(out.data() + 6, 0u);
    write_le32(out.data() + 8, klen);
    write_le32(out.data() + 12, vlen);

    if (klen > 0) {
        std::memcpy(out.data() + kWalHeaderSize, rec.key.data(), klen);
    }
    if (vlen > 0) {
        std::memcpy(out.data() + kWalHeaderSize + klen, rec.value.data(), vlen);
    }

    const std::uint32_t checksum =
        crc32(std::span<const std::uint8_t>(out.data(), kWalHeaderSize + klen + vlen));
    write_le32(out.data() + kWalHeaderSize + klen + vlen, checksum);
    return out;
}

DecodeResult decode_record(std::span<const std::uint8_t> buf) {
    DecodeResult res;
    if (buf.empty()) {
        res.status = DecodeStatus::Eof;
        return res;
    }
    if (buf.size() < kWalHeaderSize) {
        res.status = DecodeStatus::PartialTail;
        return res;
    }

    const std::uint32_t magic = read_le32(buf.data());
    if (magic != kWalMagic) {
        res.status = DecodeStatus::Corrupt;
        return res;
    }

    const std::uint8_t version = buf[4];
    const std::uint8_t op_raw = buf[5];
    if (version != kWalVersion ||
        (op_raw != static_cast<std::uint8_t>(WalOp::Put) &&
         op_raw != static_cast<std::uint8_t>(WalOp::Delete))) {
        res.status = DecodeStatus::Corrupt;
        return res;
    }

    const std::uint32_t klen = read_le32(buf.data() + 8);
    const std::uint32_t vlen = read_le32(buf.data() + 12);
    if (klen > kMaxKeyBytes || vlen > kMaxValueBytes) {
        res.status = DecodeStatus::Corrupt;
        return res;
    }

    const std::size_t total_len =
        kWalHeaderSize + static_cast<std::size_t>(klen) + static_cast<std::size_t>(vlen) + kWalTrailerSize;
    if (buf.size() < total_len) {
        res.status = DecodeStatus::PartialTail;
        return res;
    }

    const std::size_t body_len = kWalHeaderSize + static_cast<std::size_t>(klen) + static_cast<std::size_t>(vlen);
    const std::uint32_t expected_crc = read_le32(buf.data() + body_len);
    const std::uint32_t actual_crc = crc32(buf.subspan(0, body_len));
    if (expected_crc != actual_crc) {
        res.status = DecodeStatus::Corrupt;
        return res;
    }

    res.status = DecodeStatus::Ok;
    res.bytes_consumed = total_len;
    res.record.op = static_cast<WalOp>(op_raw);
    res.record.key.assign(reinterpret_cast<const char*>(buf.data() + kWalHeaderSize), klen);
    if (res.record.op == WalOp::Put && vlen > 0) {
        res.record.value.assign(reinterpret_cast<const char*>(buf.data() + kWalHeaderSize + klen), vlen);
    }
    return res;
}

}  // namespace walbench
