#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

inline constexpr std::size_t PAGE_SIZE = 4096;
inline constexpr std::size_t BUFFER_POOL_SIZE = 100;

using PageId = std::uint32_t;
using FrameId = std::size_t;
using PageOffset = std::uint64_t;
using PageData = std::array<std::uint8_t, PAGE_SIZE>;
