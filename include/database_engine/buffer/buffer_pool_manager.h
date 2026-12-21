#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include "database_engine/constants.h"
#include "database_engine/buffer/lru_replacer.h"
#include "database_engine/storage/disk/disk_manager.h"

class BufferPoolManager {
public:
    explicit BufferPoolManager(DiskManager& disk_manager);

    // Page operations:
    PageData& fetch_page(PageId page_id);
    PageId create_page();
    // Removes a cached page; dirty data is flushed and the disk copy is retained.
    void evict_page(PageId page_id);

private:
    FrameId acquire_frame();

    DiskManager& disk_manager;
    LRUReplacer replacer;

    std::vector<PageData> frames;
    std::unordered_map<PageId, FrameId> pages_table;
    std::array<bool, BUFFER_POOL_SIZE> is_dirty{};
    std::array<bool, BUFFER_POOL_SIZE> is_page_valid{};
    std::vector<FrameId> free_frames_ids;
    std::array<PageId, BUFFER_POOL_SIZE> pages_ids{};
    std::array<std::size_t, BUFFER_POOL_SIZE> pin_counter{};
};
