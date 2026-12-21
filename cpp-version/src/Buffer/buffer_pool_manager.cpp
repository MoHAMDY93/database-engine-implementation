#include "Buffer/BufferPoolManager.h"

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
        return frames[frame_id];
    }
    FrameId frame_id{};
    const bool uses_free_frame = !free_frames_ids.empty();

    if (!uses_free_frame) {
        // then we have to evict a page
        // todo: implement a real algorithm rather than just evicting the last frame
        frame_id = BUFFER_POOL_SIZE - 1;

        const PageId old_page_id = pages_ids[frame_id];
        if (is_dirty[frame_id]) {
            disk_manager.write_page(old_page_id, frames[frame_id]);
        }
    } else {
        frame_id = free_frames_ids.back();
    }

    PageData loaded_page{};
    if (!disk_manager.read_page(page_id, loaded_page)) {
        throw runtime_error("Requested page does not exist on disk");
    }

    if (uses_free_frame) {
        free_frames_ids.pop_back();
    } else {
        const PageId old_page_id = pages_ids[frame_id];
        pages_table.erase(old_page_id);
    }

    frames[frame_id] = loaded_page;

    // Last, update the metadata
    pages_ids[frame_id] = page_id;
    is_dirty[frame_id] = false;
    is_page_valid[frame_id] = true;
    pages_table[page_id] = frame_id;

    return frames[frame_id];
}


PageId BufferPoolManager::create_page() {
    FrameId frame_id{};
    const bool uses_free_frame = !free_frames_ids.empty();

    if (!uses_free_frame) {
        // then we have to evict a page
        // TODO use the LRU instead of the current dummy placeholder
        frame_id = BUFFER_POOL_SIZE - 1;

        // check if this frame is dirty
        if (is_dirty[frame_id]) {
            disk_manager.write_page(pages_ids[frame_id], frames[frame_id]);
        }
    } else {
        frame_id = free_frames_ids.back();
    }

    const PageId new_page_id = disk_manager.create_page();
    PageData new_page_data{};
    if (!disk_manager.read_page(new_page_id, new_page_data)) {
        throw runtime_error("Newly created page could not be read from disk");
    }

    if (uses_free_frame) {
        free_frames_ids.pop_back();
    } else {
        pages_table.erase(pages_ids[frame_id]);
    }
    frames[frame_id] = new_page_data;

    // update the metadata:
    pages_ids[frame_id] = new_page_id;
    pages_table[new_page_id] = frame_id;
    is_dirty[frame_id] = false;
    is_page_valid[frame_id] = true;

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

    pages_table.erase(page_entry);
    is_page_valid[frame_id] = false;
    is_dirty[frame_id] = false;
    free_frames_ids.push_back(frame_id);
}

int main() {
    const string filename = "disk_manager_test.bin";

    const uint32_t first_page_id = 42;
    const uint32_t second_page_id = 9001;
    PageId created_page_id{};

    PageData first_page_data{};
    PageData second_page_data{};

    // Prepare test data
    for (size_t i = 0; i < PAGE_SIZE; ++i) {
        first_page_data[i] = static_cast<uint8_t>(i % 251);
        second_page_data[i] = static_cast<uint8_t>((i * 3 + 17) % 251);
    }

    // Phase 1: Create, write, and destroy the DiskManager
    {
        DiskManager dm(filename);

        dm.write_page(first_page_id, first_page_data);
        dm.write_page(second_page_id, second_page_data);
        dm.print_metadata();

        // Make sure the metadata is persisted before destruction
        dm.save_dm();
    }
    // Phase 2: Reopen the same file (deserialization)
    {
        DiskManager dm(filename);
        dm.print_metadata();

        PageData first_page_read{};
        PageData second_page_read{};

        dm.read_page(first_page_id, first_page_read);
        dm.read_page(second_page_id, second_page_read);

        if (first_page_read != first_page_data ||
            second_page_read != second_page_data) {
            throw runtime_error("Deserialization test failed!");
        }

        cout << "Deserialization test passed!\n";
    }

    // Phase 3: Fetch pages through the buffer pool manager
    {
        DiskManager dm(filename);
        BufferPoolManager bpm(dm);

        PageData& first_page_fetched = bpm.fetch_page(first_page_id);
        PageData& first_page_cached = bpm.fetch_page(first_page_id);
        PageData& second_page_fetched = bpm.fetch_page(second_page_id);

        if (first_page_fetched != first_page_data ||
            second_page_fetched != second_page_data ||
            &first_page_fetched != &first_page_cached) {
            throw runtime_error("Buffer pool fetch test failed!");
        }

        cout << "Buffer pool fetch test passed!\n";
    }

    // Phase 4: Create a page through the buffer pool manager
    {
        DiskManager dm(filename);
        BufferPoolManager bpm(dm);

        created_page_id = bpm.create_page();
        const PageData expected_page_data = Page(created_page_id).get_data();
        PageData& created_page = bpm.fetch_page(created_page_id);

        if (created_page != expected_page_data) {
            throw runtime_error("Buffer pool create-page test failed!");
        }

        dm.save_dm();
        cout << "Buffer pool create-page test passed!\n";
    }

    // Phase 5: Reopen the database and fetch the created page
    {
        DiskManager dm(filename);
        BufferPoolManager bpm(dm);

        PageData& reopened_page = bpm.fetch_page(created_page_id);
        const PageData expected_page_data = Page(created_page_id).get_data();
        if (reopened_page != expected_page_data) {
            throw runtime_error("Created-page persistence test failed!");
        }

        cout << "Created-page persistence test passed!\n";
    }

    // Phase 6: Evict a cached page and verify it is reloaded from disk
    {
        DiskManager dm(filename);
        BufferPoolManager bpm(dm);

        PageData& cached_page = bpm.fetch_page(first_page_id);
        if (cached_page != first_page_data) {
            throw runtime_error("Buffer pool eviction setup failed!");
        }

        PageData updated_page_data = first_page_data;
        updated_page_data[0] ^= 0xFF;
        dm.write_page(first_page_id, updated_page_data);

        bpm.evict_page(first_page_id);
        PageData& reloaded_page = bpm.fetch_page(first_page_id);
        if (reloaded_page != updated_page_data) {
            throw runtime_error("Buffer pool eviction test failed!");
        }

        dm.write_page(first_page_id, first_page_data);
        cout << "Buffer pool eviction test passed!\n";
    }
}
