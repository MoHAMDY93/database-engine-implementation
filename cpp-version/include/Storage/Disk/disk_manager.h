#pragma once

#include "Storage/Page/page.h"
#include <cstdint>
#include <unordered_map>
#include <fstream>

class DiskManager {
private:
    string filename;
    unordered_map<uint32_t, uint64_t> page_dir;
    vector<uint64_t> deleted_pages;
    fstream db_file;
    uint64_t capacity{100};

    // private helpers
    uint64_t allocate_page();
    void resize_file();
    uint64_t get_num_pages() const;
    void write_page_to_file(uint64_t offset, const array<uint8_t, PAGE_SIZE>& data);
    void read_page_from_file(uint64_t offset, array<uint8_t, PAGE_SIZE>& data);

public:
    DiskManager(const string& filename);

    // Metadata persistence keepers
    void save_dm();
    void load_dm();

    // CRUD
    void write_page(
        uint32_t page_id,
        const array<uint8_t, PAGE_SIZE>& data
    );
    void read_page(
        uint32_t page_id,
        array<uint8_t, PAGE_SIZE>& data
    );
    void delete_page(uint32_t page_id);

    // testing
    void print_metadata() const;
};