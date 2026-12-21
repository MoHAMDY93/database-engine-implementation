#include "database_engine/storage/disk/disk_manager.h"
#include "database_engine/storage/page/page.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <limits>
#include <type_traits>

namespace {
constexpr uint64_t METADATA_FORMAT_V2 = 0x324154454D4244ULL;

template <typename T>
void append_value(vector<uint8_t>& buffer, const T& value) {
    static_assert(is_trivially_copyable_v<T>);
    if (sizeof(T) > buffer.max_size() - buffer.size()) {
        throw length_error("Metadata is too large to serialize");
    }

    const size_t offset = buffer.size();
    buffer.resize(offset + sizeof(T));
    memcpy(buffer.data() + offset, &value, sizeof(T));
}

template <typename T>
void append_page_value(PageData& buffer, size_t& offset, const T& value) {
    static_assert(is_trivially_copyable_v<T>);
    if (offset > buffer.size() || sizeof(T) > buffer.size() - offset) {
        throw length_error("Metadata header exceeds metadata page size");
    }

    memcpy(buffer.data() + offset, &value, sizeof(T));
    offset += sizeof(T);
}

void append_page_bytes(
    PageData& buffer,
    size_t& offset,
    const void* data,
    size_t size
) {
    if (offset > buffer.size() || size > buffer.size() - offset) {
        throw length_error("Metadata header exceeds metadata page size");
    }

    if (size > 0) {
        memcpy(buffer.data() + offset, data, size);
    }
    offset += size;
}

template <typename T>
T read_value(const uint8_t* buffer, size_t buffer_size, size_t& offset) {
    static_assert(is_trivially_copyable_v<T>);
    if (offset > buffer_size || sizeof(T) > buffer_size - offset) {
        throw runtime_error("Invalid metadata: truncated data");
    }

    T value{};
    memcpy(&value, buffer + offset, sizeof(T));
    offset += sizeof(T);
    return value;
}
}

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
    vector<uint8_t> metadata;
    const uint64_t page_dir_size = page_dir.size();
    append_value(metadata, page_dir_size);

    for (const auto& [page_id, page_offset] : page_dir) {
        const uint32_t reserved{0};
        append_value(metadata, page_id);
        append_value(metadata, reserved);
        append_value(metadata, page_offset);
    }

    const uint64_t deleted_pages_size = deleted_pages.size();
    append_value(metadata, deleted_pages_size);
    for (const PageOffset page_offset : deleted_pages) {
        append_value(metadata, page_offset);
    }

    if (capacity > numeric_limits<uint64_t>::max() / PAGE_SIZE) {
        throw overflow_error("Database capacity exceeds supported file size");
    }
    const uint64_t metadata_offset = capacity * PAGE_SIZE;
    if (metadata.size() > numeric_limits<uint64_t>::max() - metadata_offset) {
        throw length_error("Metadata is too large to serialize");
    }
    if (metadata_offset > static_cast<uint64_t>(numeric_limits<streamoff>::max()) ||
        metadata.size() > static_cast<size_t>(numeric_limits<streamsize>::max())) {
        throw length_error("Metadata exceeds supported file size");
    }

    const uint64_t filename_size = filename.size();
    PageData header{};
    size_t header_offset{0};
    append_page_value(header, header_offset, capacity);
    append_page_value(header, header_offset, filename_size);
    append_page_bytes(header, header_offset, filename.data(), filename.size());
    const uint64_t metadata_format = METADATA_FORMAT_V2;
    const uint64_t metadata_size = metadata.size();
    append_page_value(header, header_offset, metadata_format);
    append_page_value(header, header_offset, metadata_size);

    filesystem::resize_file(filename, metadata_offset + metadata.size());
    db_file.clear();
    db_file.seekp(static_cast<streamoff>(metadata_offset), ios::beg);
    if (!db_file) {
        throw runtime_error("Failed to seek to metadata payload for writing");
    }

    db_file.write(
        reinterpret_cast<const char*>(metadata.data()),
        static_cast<streamsize>(metadata.size())
    );
    db_file.flush();
    if (!db_file) {
        throw runtime_error("Failed to write metadata payload");
    }

    write_page_to_file(0, header);
}

void DiskManager::load_dm() {
    size_t offset{0};
    PageData buffer{};

    read_page_from_file(0, buffer);

    capacity = read_value<uint64_t>(buffer.data(), buffer.size(), offset);
    if (capacity == 0 || capacity > numeric_limits<uint64_t>::max() / PAGE_SIZE) {
        throw runtime_error("Invalid metadata: database capacity is out of range");
    }

    const uint64_t filename_size =
        read_value<uint64_t>(buffer.data(), buffer.size(), offset);
    if (filename_size > buffer.size() - offset) {
        throw runtime_error("Invalid metadata: filename size exceeds metadata page");
    }
    const size_t filename_bytes = static_cast<size_t>(filename_size);
    filename.resize(filename_bytes);
    if (filename_bytes > 0) {
        memcpy(filename.data(), buffer.data() + offset, filename_bytes);
    }
    offset += filename_bytes;

    page_dir.clear();
    deleted_pages.clear();

    auto load_page_directories = [this](
        const uint8_t* source,
        size_t source_size,
        size_t& source_offset,
        uint64_t page_dir_size,
        bool require_exact_size
    ) {
        constexpr size_t PAGE_DIRECTORY_ENTRY_SIZE =
            sizeof(PageId) + sizeof(uint32_t) + sizeof(PageOffset);
        if (source_offset > source_size ||
            page_dir_size > (source_size - source_offset) / PAGE_DIRECTORY_ENTRY_SIZE) {
            throw runtime_error("Invalid metadata: page directory exceeds metadata size");
        }

        for (uint64_t i = 0; i < page_dir_size; ++i) {
            const PageId page_id = read_value<PageId>(source, source_size, source_offset);
            (void)read_value<uint32_t>(source, source_size, source_offset);
            const PageOffset page_offset =
                read_value<PageOffset>(source, source_size, source_offset);
            page_dir.emplace(page_id, page_offset);
        }

        const uint64_t deleted_pages_size =
            read_value<uint64_t>(source, source_size, source_offset);
        if (source_offset > source_size ||
            deleted_pages_size >
                (source_size - source_offset) / sizeof(PageOffset)) {
            throw runtime_error("Invalid metadata: deleted page list exceeds metadata size");
        }

        for (uint64_t i = 0; i < deleted_pages_size; ++i) {
            deleted_pages.push_back(
                read_value<PageOffset>(source, source_size, source_offset)
            );
        }

        if (require_exact_size && source_offset != source_size) {
            throw runtime_error("Invalid metadata: unexpected trailing data");
        }
    };

    const uint64_t metadata_format_or_page_count =
        read_value<uint64_t>(buffer.data(), buffer.size(), offset);
    if (metadata_format_or_page_count == METADATA_FORMAT_V2) {
        const uint64_t metadata_size =
            read_value<uint64_t>(buffer.data(), buffer.size(), offset);
        const uint64_t metadata_offset = capacity * PAGE_SIZE;
        const uint64_t file_size = filesystem::file_size(filename);
        if (metadata_offset > file_size || metadata_size > file_size - metadata_offset) {
            throw runtime_error("Invalid metadata: metadata payload exceeds database file");
        }
        if (metadata_size > numeric_limits<size_t>::max() ||
            metadata_size > static_cast<uint64_t>(numeric_limits<streamsize>::max()) ||
            metadata_offset >
                static_cast<uint64_t>(numeric_limits<streamoff>::max())) {
            throw runtime_error("Invalid metadata: metadata payload is too large");
        }

        vector<uint8_t> metadata(static_cast<size_t>(metadata_size));
        db_file.clear();
        db_file.seekg(static_cast<streamoff>(metadata_offset), ios::beg);
        if (!db_file) {
            throw runtime_error("Failed to seek to metadata payload for reading");
        }
        db_file.read(
            reinterpret_cast<char*>(metadata.data()),
            static_cast<streamsize>(metadata.size())
        );
        if (!db_file) {
            throw runtime_error("Failed to read metadata payload");
        }

        size_t metadata_position{0};
        const uint64_t page_dir_size =
            read_value<uint64_t>(metadata.data(), metadata.size(), metadata_position);
        load_page_directories(
            metadata.data(),
            metadata.size(),
            metadata_position,
            page_dir_size,
            true
        );
        return;
    }

    load_page_directories(
        buffer.data(),
        buffer.size(),
        offset,
        metadata_format_or_page_count,
        false
    );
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
    if (capacity > numeric_limits<uint64_t>::max() / 2) {
        throw overflow_error("Database capacity exceeds supported file size");
    }
    const uint64_t new_capacity = capacity * 2;
    if (new_capacity > numeric_limits<uint64_t>::max() / PAGE_SIZE) {
        throw overflow_error("Database capacity exceeds supported file size");
    }

    const uint64_t new_size = new_capacity * PAGE_SIZE;
    filesystem::resize_file(filename, new_size);
    capacity = new_capacity;
    db_file.clear();
    save_dm();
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
