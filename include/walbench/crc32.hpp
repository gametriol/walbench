#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace walbench {

/**
 * @brief Compute standard IEEE 802.3 CRC32 checksum with zero external dependencies.
 */
std::uint32_t crc32(std::span<const std::uint8_t> data) noexcept;

}  // namespace walbench
