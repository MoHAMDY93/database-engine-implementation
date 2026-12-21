#include "database_engine/buffer/buffer_pool_manager.h"
#include "database_engine/buffer/lru_replacer.h"
#include "database_engine/storage/page/page.h"
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

int main() {
    {
        LRUReplacer replacer;
        replacer.Insert(0);
        replacer.Insert(1);

        const auto first_evicted = replacer.Evict();
        const auto second_evicted = replacer.Evict();
        if (!first_evicted || *first_evicted != 0 ||
            !second_evicted || *second_evicted != 1 || replacer.Evict()) {
            throw runtime_error("LRU replacer eviction test failed!");
        }

        replacer.Insert(2);
        replacer.Insert(3);
        replacer.Insert(2);
        const auto duplicate_insert_evicted = replacer.Evict();
        if (!duplicate_insert_evicted || *duplicate_insert_evicted != 3) {
            throw runtime_error("LRU replacer duplicate-insert test failed!");
        }

        replacer.Remove(2);
        if (replacer.Evict()) {
            throw runtime_error("LRU replacer removal test failed!");
        }
    }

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

    vector<PageId> replacement_test_pages;
    {
        DiskManager dm(filename);
        replacement_test_pages.reserve(BUFFER_POOL_SIZE + 1);
        for (size_t i = 0; i <= BUFFER_POOL_SIZE; ++i) {
            replacement_test_pages.push_back(dm.create_page());
        }
        dm.save_dm();
    }

    {
        DiskManager dm(filename);
        BufferPoolManager bpm(dm);
        for (size_t i = 0; i < BUFFER_POOL_SIZE; ++i) {
            bpm.fetch_page(replacement_test_pages[i]);
        }

        PageData expected_after_fetch_eviction{};
        expected_after_fetch_eviction[0] = 0xA5;
        dm.write_page(replacement_test_pages[1], expected_after_fetch_eviction);
        bpm.fetch_page(replacement_test_pages[0]);
        bpm.fetch_page(replacement_test_pages[BUFFER_POOL_SIZE]);
        if (bpm.fetch_page(replacement_test_pages[1]) != expected_after_fetch_eviction) {
            throw runtime_error("Buffer pool LRU fetch eviction test failed!");
        }

        PageData expected_after_create_eviction{};
        expected_after_create_eviction[0] = 0x5A;
        dm.write_page(replacement_test_pages[3], expected_after_create_eviction);
        const PageId new_page_id = bpm.create_page();
        if (bpm.fetch_page(replacement_test_pages[3]) != expected_after_create_eviction ||
            bpm.fetch_page(new_page_id) != Page(new_page_id).get_data()) {
            throw runtime_error("Buffer pool LRU create eviction test failed!");
        }

        dm.save_dm();
        cout << "Buffer pool LRU eviction tests passed!\n";
    }
}