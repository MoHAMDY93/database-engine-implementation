#include "Storage/Disk/disk_manager.h"
#include <algorithm>
#include <filesystem>
#include <limits>

DiskManager::DiskManager(const string& filename) {
    this->filename = filename;

    // first try to open this file in the read-write mode
    db_file.open(filename, ios::binary | ios::in | ios::out);

    // if the file does not exist, then we will create a new one and open it after
    if (!db_file.is_open()) {
        db_file.clear();
        db_file.open(filename, ios::binary | ios::trunc | ios::in | ios::out);

        if (!db_file.is_open()) {
            throw runtime_error("Failed to create database file");
        }

        uint64_t new_size = capacity * PAGE_SIZE;

        db_file.close();
        filesystem::resize_file(filename, new_size);

        db_file.open(filename, ios::binary | ios::in | ios::out);

        if (!db_file.is_open()) {
            throw runtime_error("Failed to reopen database file");
        }

        // save the new created file metadata
        save_dm();

        cout << "A new database file is created\n";
    }
    else {
        // read the exisiting file metadata
        load_dm();

        cout << "Database file opened successfully\n";
    }
}

void DiskManager::save_dm() {
    size_t offset{0};
    PageData buffer{};

    // save the page capacity
    memcpy(buffer.data() + offset, &capacity, sizeof(capacity));
    offset += sizeof(capacity);

    // save the file name size
    uint64_t filename_size = filename.size();
    memcpy(buffer.data() + offset, &filename_size, sizeof(filename_size));
    offset += sizeof(filename_size);

    // save the file name itself
    const size_t filename_bytes = static_cast<size_t>(filename_size);
    memcpy(buffer.data() + offset, filename.c_str(), filename_bytes);
    offset += filename_bytes;

    // save the page_dir size
    uint64_t page_dir_size = page_dir.size();
    memcpy(buffer.data() + offset, &page_dir_size, sizeof(page_dir_size));
    offset += sizeof(page_dir_size);

    // now save the actual page_dir
    for (auto& [page_id, page_offset] : page_dir) {
        const uint32_t reserved{0};
        memcpy(buffer.data() + offset, &page_id, sizeof(page_id));
        offset += sizeof(page_id);
        memcpy(buffer.data() + offset, &reserved, sizeof(reserved));
        offset += sizeof(reserved);
        memcpy(buffer.data() + offset, &page_offset, sizeof(page_offset));
        offset += sizeof(page_offset);
    }

    // save the deleted pages size
    uint64_t deleted_pages_size = deleted_pages.size();
    memcpy(buffer.data() + offset, &deleted_pages_size, sizeof(deleted_pages_size));
    offset += sizeof(deleted_pages_size);

    // now save the deleted pages offsets
    for (auto& page_offset : deleted_pages) {
        memcpy(buffer.data() + offset, &page_offset, sizeof(page_offset));
        offset += sizeof(page_offset);
    }

    write_page_to_file(0, buffer);
}

void DiskManager::load_dm() {
    size_t offset{0};
    PageData buffer{};

    read_page_from_file(0, buffer);

    // load the page capacity
    memcpy(&capacity, buffer.data() + offset, sizeof(capacity));
    offset += sizeof(capacity);

    // load the file name size
    uint64_t filename_size{};
    memcpy(&filename_size, buffer.data() + offset, sizeof(filename_size));
    offset += sizeof(filename_size);

    // load the file name itself
    if (filename_size > PAGE_SIZE - offset) {
        throw runtime_error("Invalid metadata: filename size exceeds metadata page");
    }
    const size_t filename_bytes = static_cast<size_t>(filename_size);
    filename.resize(filename_bytes);
    if (filename_bytes > 0) {
        memcpy(filename.data(), buffer.data() + offset, filename_bytes);
    }
    offset += filename_bytes;

    // load the page_dir size
    uint64_t page_dir_size{};
    memcpy(&page_dir_size, buffer.data() + offset, sizeof(page_dir_size));
    offset += sizeof(page_dir_size);

    // now load the actual page_dir
    page_dir.clear();
    for (uint64_t i = 0; i < page_dir_size; ++i) {
        PageId page_id{};
        PageOffset page_offset{};
        memcpy(&page_id, buffer.data() + offset, sizeof(page_id));
        offset += sizeof(page_id) + sizeof(PageId);
        memcpy(&page_offset, buffer.data() + offset, sizeof(page_offset));
        offset += sizeof(page_offset);
        page_dir[page_id] = page_offset;
    }

    // load the deleted pages size
    uint64_t deleted_pages_size{};
    memcpy(&deleted_pages_size, buffer.data() + offset, sizeof(deleted_pages_size));
    offset += sizeof(deleted_pages_size);

    // now load the deleted pages offsets
    deleted_pages.clear();
    for (uint64_t i = 0; i < deleted_pages_size; ++i) {
        PageOffset page_offset{};
        memcpy(&page_offset, buffer.data() + offset, sizeof(page_offset));
        offset += sizeof(page_offset);
        deleted_pages.push_back(page_offset);
    }
}

void DiskManager::print_metadata() const {
    vector<pair<PageId, PageOffset>> sorted_pages(page_dir.begin(), page_dir.end());
    sort(sorted_pages.begin(), sorted_pages.end(),
        [](const auto& left, const auto& right) {
            return left.first < right.first;
        });

    cout << "\n=== DiskManager Metadata ===\n"
         << "Database file: " << filename << '\n'
         << "Page capacity: " << capacity << '\n'
         << "Active pages: " << page_dir.size() << '\n'
         << "Deleted pages: " << deleted_pages.size() << '\n';

    cout << "\nPage directory (logical ID -> file offset / physical slot):\n";
    if (sorted_pages.empty()) {
        cout << "  (no pages)\n";
    }
    else {
        for (const auto& [page_id, page_offset] : sorted_pages) {
            cout << "  " << page_id << " -> " << page_offset
                 << " bytes / slot " << page_offset / PAGE_SIZE << '\n';
        }
    }

    cout << "\nDeleted page offsets:\n";
    if (deleted_pages.empty()) {
        cout << "  (none)\n";
    }
    else {
        for (PageOffset page_offset : deleted_pages) {
            cout << "  " << page_offset << " bytes / slot "
                 << page_offset / PAGE_SIZE << '\n';
        }
    }
    cout << "============================\n\n";
}

void DiskManager::write_page_to_file(PageOffset offset, const PageData& data) {
    db_file.seekp(static_cast<streamoff>(offset), ios::beg);
    if (!db_file) {
        throw runtime_error("Failed to seek to page offset for writing");
    }

    db_file.write(reinterpret_cast<const char*>(data.data()), PAGE_SIZE);
    db_file.flush();
    if (!db_file) {
        throw runtime_error("Failed to write page to disk");
    }
}

void DiskManager::read_page_from_file(PageOffset offset, PageData& data) {
    db_file.seekg(static_cast<streamoff>(offset), ios::beg);
    if (!db_file) {
        throw runtime_error("Failed to seek to page offset for reading");
    }

    db_file.read(reinterpret_cast<char*>(data.data()), PAGE_SIZE);
    if (!db_file) {
        throw runtime_error("Failed to read page from disk");
    }
}

void DiskManager::resize_file() {
    // we just multiply the capacity of the file by 2
    capacity *= 2;
    uint64_t new_size = capacity * PAGE_SIZE;
    filesystem::resize_file(filename, new_size);
}

uint64_t DiskManager::get_num_pages() const {
    return page_dir.size();
}

PageOffset DiskManager::allocate_page() {
    // We first check for the deletd pages
    if (!deleted_pages.empty()) {
        PageOffset offset = deleted_pages.back();
        deleted_pages.pop_back();

        return offset;
    }

    const uint64_t page_index = get_num_pages() + 1;

    // check if there is enough space
    if (page_index >= capacity) {
        resize_file();
    }

    Page new_page(static_cast<PageId>(page_index));
    PageOffset offset = page_index * PAGE_SIZE;
    const auto page_data = new_page.get_data();

    write_page_to_file(offset, page_data);

    return offset;
}

PageId DiskManager::create_page() {
    PageId page_id{1};
    for (const auto& [existing_page_id, page_offset] : page_dir) {
        (void)page_offset;
        if (existing_page_id >= page_id) {
            if (existing_page_id == std::numeric_limits<PageId>::max()) {
                throw overflow_error("No page IDs are available");
            }
            page_id = existing_page_id + 1;
        }
    }

    const PageData page_data = Page(page_id).get_data();
    const PageOffset page_offset = allocate_page();
    write_page_to_file(page_offset, page_data);
    page_dir.emplace(page_id, page_offset);
    return page_id;
}

void DiskManager::write_page(PageId page_id, const PageData& data) {
    PageOffset offset{0};

    // check if this page in the page directory
    if (page_dir.find(page_id) != page_dir.end()) {
        offset = page_dir[page_id];
    }
    else {
        // if the page is not in the page dir, then allocate a new one
        offset = allocate_page();
    }

    write_page_to_file(offset, data);

    // then update the page dir
    page_dir[page_id] = offset;
}

bool DiskManager::read_page(PageId page_id, PageData& data) {
    // check if the page in the pgae directory
    if (page_dir.find(page_id) == page_dir.end()) {
        cout << "The requested page is not found\n";
        return false;
    }
    PageOffset offset = page_dir[page_id];
    read_page_from_file(offset, data);
    return true;
}

void DiskManager::delete_page(PageId page_id) {
    // check if the page in the pgae directory
    if (page_dir.find(page_id) == page_dir.end()) {
        cout << "The requested page is not found\n";
        return;
    }
    // we r gonna sofe delete the page rather than deallocation of its physical space
    PageOffset offset = page_dir[page_id];
    deleted_pages.push_back(offset);

    // remove the page from the pafe dir
    page_dir.erase(page_id);

    cout << "The page is deleted successfully\n";
}

// int main() {
//     const string filename = "disk_manager_test.bin";

//     const uint32_t first_page_id = 42;
//     const uint32_t second_page_id = 9001;

//     PageData first_page_data{};
//     PageData second_page_data{};

//     // Prepare test data
//     for (size_t i = 0; i < PAGE_SIZE; ++i) {
//         first_page_data[i] = static_cast<uint8_t>(i % 251);
//         second_page_data[i] = static_cast<uint8_t>((i * 3 + 17) % 251);
//     }

//     // Phase 1: Create, write, and destroy the DiskManager
//     {
//         DiskManager dm(filename);

//         dm.write_page(first_page_id, first_page_data);
//         dm.write_page(second_page_id, second_page_data);
//         dm.print_metadata();

//         // Make sure the metadata is persisted before destruction
//         dm.save_dm();
//     }

    // // Phase 2: Reopen the same file (deserialization)
    // {
    //     DiskManager dm(filename);
    //     dm.print_metadata();

    //     PageData first_page_read{};
    //     PageData second_page_read{};

    //     dm.read_page(first_page_id, first_page_read);
    //     dm.read_page(second_page_id, second_page_read);

    //     if (first_page_read != first_page_data ||
    //         second_page_read != second_page_data) {
    //         throw runtime_error("Deserialization test failed!");
    //     }

    //     cout << "Deserialization test passed!\n";
    // }

//     // Pahse 3: Delete a page
//     {
//         DiskManager dm(filename);
//         dm.delete_page(first_page_id);
//         dm.save_dm();
//     }
//     {
//         DiskManager dm(filename);
//         dm.load_dm();
//         dm.print_metadata();
//     }

//     return 0;
// }