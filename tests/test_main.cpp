#include "database_engine/buffer/buffer_pool_manager.h"
#include "database_engine/buffer/lru_replacer.h"
#include "database_engine/storage/page/page.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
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
    filesystem::remove(filename);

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

    const string large_metadata_filename = "disk_manager_large_metadata_test.bin";
    filesystem::remove(large_metadata_filename);
    PageId last_large_page_id{};
    PageData large_metadata_page_data{};
    large_metadata_page_data[0] = 0xA5;
    {
        DiskManager dm(large_metadata_filename);
        for (size_t i = 0; i < 300; ++i) {
            last_large_page_id = dm.create_page();
        }
        dm.write_page(last_large_page_id, large_metadata_page_data);
        dm.save_dm();
    }

    {
        DiskManager dm(large_metadata_filename);
        PageData loaded_page{};
        if (!dm.read_page(last_large_page_id, loaded_page) ||
            loaded_page != large_metadata_page_data) {
            throw runtime_error("Large metadata persistence test failed!");
        }
    }

    {
        fstream file(
            large_metadata_filename,
            ios::binary | ios::in | ios::out
        );
        if (!file.is_open()) {
            throw runtime_error("Failed to open large metadata test file");
        }

        const uint64_t invalid_metadata_size = numeric_limits<uint64_t>::max();
        const streamoff metadata_size_offset =
            2 * static_cast<streamoff>(sizeof(uint64_t)) +
            static_cast<streamoff>(large_metadata_filename.size()) +
            static_cast<streamoff>(sizeof(uint64_t));
        file.seekp(metadata_size_offset, ios::beg);
        file.write(
            reinterpret_cast<const char*>(&invalid_metadata_size),
            sizeof(invalid_metadata_size)
        );
        if (!file) {
            throw runtime_error("Failed to corrupt metadata test size");
        }
    }

    bool invalid_metadata_rejected = false;
    try {
        DiskManager dm(large_metadata_filename);
    } catch (const runtime_error&) {
        invalid_metadata_rejected = true;
    }
    if (!invalid_metadata_rejected) {
        throw runtime_error("Invalid metadata bounds test failed!");
    }
    filesystem::remove(large_metadata_filename);

    const string legacy_metadata_filename = "disk_manager_legacy_metadata_test.bin";
    filesystem::remove(legacy_metadata_filename);
    const uint64_t legacy_capacity{10};
    const PageId legacy_page_id{7};
    const uint32_t legacy_reserved{0};
    const PageOffset legacy_page_offset{PAGE_SIZE};
    const uint64_t legacy_deleted_pages_size{0};
    PageData legacy_page_data{};
    legacy_page_data[0] = 0x5A;

    PageData legacy_header{};
    size_t legacy_header_offset{0};
    auto append_legacy_value = [&legacy_header, &legacy_header_offset](const auto& value) {
        memcpy(legacy_header.data() + legacy_header_offset, &value, sizeof(value));
        legacy_header_offset += sizeof(value);
    };
    const uint64_t legacy_filename_size = legacy_metadata_filename.size();
    const uint64_t legacy_page_dir_size{1};
    append_legacy_value(legacy_capacity);
    append_legacy_value(legacy_filename_size);
    memcpy(
        legacy_header.data() + legacy_header_offset,
        legacy_metadata_filename.data(),
        legacy_metadata_filename.size()
    );
    legacy_header_offset += legacy_metadata_filename.size();
    append_legacy_value(legacy_page_dir_size);
    append_legacy_value(legacy_page_id);
    append_legacy_value(legacy_reserved);
    append_legacy_value(legacy_page_offset);
    append_legacy_value(legacy_deleted_pages_size);

    {
        ofstream file(legacy_metadata_filename, ios::binary | ios::trunc);
        if (!file.is_open()) {
            throw runtime_error("Failed to create legacy metadata test file");
        }
    }
    filesystem::resize_file(legacy_metadata_filename, legacy_capacity * PAGE_SIZE);
    {
        fstream file(
            legacy_metadata_filename,
            ios::binary | ios::in | ios::out
        );
        if (!file.is_open()) {
            throw runtime_error("Failed to open legacy metadata test file");
        }
        file.write(
            reinterpret_cast<const char*>(legacy_header.data()),
            PAGE_SIZE
        );
        file.seekp(static_cast<streamoff>(legacy_page_offset), ios::beg);
        file.write(
            reinterpret_cast<const char*>(legacy_page_data.data()),
            PAGE_SIZE
        );
        if (!file) {
            throw runtime_error("Failed to write legacy metadata test file");
        }
    }

    {
        DiskManager dm(legacy_metadata_filename);
        PageData loaded_page{};
        if (!dm.read_page(legacy_page_id, loaded_page) ||
            loaded_page != legacy_page_data) {
            throw runtime_error("Legacy metadata compatibility test failed!");
        }
        dm.save_dm();
    }
    {
        DiskManager dm(legacy_metadata_filename);
        PageData loaded_page{};
        if (!dm.read_page(legacy_page_id, loaded_page) ||
            loaded_page != legacy_page_data) {
            throw runtime_error("Legacy metadata migration test failed!");
        }
    }
    filesystem::remove(legacy_metadata_filename);
    cout << "Disk manager metadata growth and validation tests passed!\n";
}