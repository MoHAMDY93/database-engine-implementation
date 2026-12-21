#include "database_engine/buffer/buffer_pool_manager.h"
#include <optional>

BufferPoolManager::BufferPoolManager(DiskManager& disk_manager)
    : disk_manager(disk_manager),
      frames(BUFFER_POOL_SIZE, PageData{}) {
    free_frames_ids.reserve(BUFFER_POOL_SIZE);

    for (FrameId frame_id = 0; frame_id < BUFFER_POOL_SIZE; ++frame_id) {
        is_dirty[frame_id] = false;
        is_page_valid[frame_id] = false;
        free_frames_ids.push_back(frame_id);
        pin_counter[frame_id] = 0;
    }
}

FrameId BufferPoolManager::acquire_frame() {
    if (!free_frames_ids.empty()) {
        const FrameId frame_id = free_frames_ids.back();
        free_frames_ids.pop_back();
        return frame_id;
    }

    const std::optional<FrameId> victim = replacer.Evict();
    if (!victim) {
        throw runtime_error("No evictable frame available");
    }

    const FrameId frame_id = *victim;
    if (frame_id >= frames.size() || !is_page_valid[frame_id]) {
        throw runtime_error("LRU replacer returned an invalid frame");
    }

    const PageId old_page_id = pages_ids[frame_id];
    const auto page_entry = pages_table.find(old_page_id);
    if (page_entry == pages_table.end() || page_entry->second != frame_id) {
        replacer.Insert(frame_id);
        throw runtime_error("LRU replacer frame is missing from the page table");
    }

    try {
        if (is_dirty[frame_id]) {
            disk_manager.write_page(old_page_id, frames[frame_id]);
        }
    } catch (...) {
        replacer.Insert(frame_id);
        throw;
    }

    pages_table.erase(page_entry);
    is_page_valid[frame_id] = false;
    is_dirty[frame_id] = false;
    return frame_id;
}

/**
 * check if the page in the pages_table
 * if it there:
 *  just return it
 * if not:
 *  then we fetch it from the hard disk
 *  if there is space:
 *      use an empty frame
 *  if not:
 *      evict a page, and use its location
 */

PageData& BufferPoolManager::fetch_page(PageId page_id) {
    const auto page_entry = pages_table.find(page_id);
    if (page_entry != pages_table.end()) {
        const FrameId frame_id = page_entry->second;
        if (frame_id >= frames.size() || !is_page_valid[frame_id]) {
            throw runtime_error("Page table contains an invalid frame");
        }
        replacer.Insert(frame_id);
        return frames[frame_id];
    }

    PageData loaded_page{};
    if (!disk_manager.read_page(page_id, loaded_page)) {
        throw runtime_error("Requested page does not exist on disk");
    }

    const FrameId frame_id = acquire_frame();

    frames[frame_id] = loaded_page;

    // Last, update the metadata
    pages_ids[frame_id] = page_id;
    is_dirty[frame_id] = false;
    is_page_valid[frame_id] = true;
    pages_table[page_id] = frame_id;
    replacer.Insert(frame_id);

    return frames[frame_id];
}


PageId BufferPoolManager::create_page() {
    const PageId new_page_id = disk_manager.create_page();
    PageData new_page_data{};
    if (!disk_manager.read_page(new_page_id, new_page_data)) {
        throw runtime_error("Newly created page could not be read from disk");
    }

    const FrameId frame_id = acquire_frame();
    frames[frame_id] = new_page_data;

    // update the metadata:
    pages_ids[frame_id] = new_page_id;
    pages_table[new_page_id] = frame_id;
    is_dirty[frame_id] = false;
    is_page_valid[frame_id] = true;
    replacer.Insert(frame_id);

    return new_page_id;
}

void BufferPoolManager::evict_page(PageId page_id) {
    const auto page_entry = pages_table.find(page_id);
    if (page_entry == pages_table.end()) {
        return;
    }

    const FrameId frame_id = page_entry->second;
    if (is_dirty[frame_id]) {
        disk_manager.write_page(page_id, frames[frame_id]);
    }

    replacer.Remove(frame_id);
    pages_table.erase(page_entry);
    is_page_valid[frame_id] = false;
    is_dirty[frame_id] = false;
    free_frames_ids.push_back(frame_id);
}
