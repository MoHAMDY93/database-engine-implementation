#pragma once

#include "database_engine/constants.h"
#include "database_engine/storage/page/page.h"
#include <cstdint>
#include <unordered_map>
#include <fstream>

class DiskManager {
private:
    string filename;
    unordered_map<PageId, PageOffset> page_dir;
    vector<PageOffset> deleted_pages;
    fstream db_file;
    uint64_t capacity{100};

    // private helpers
    PageOffset allocate_page();
    void resize_file();
    uint64_t get_num_pages() const;
    void write_page_to_file(PageOffset offset, const PageData& data);
    void read_page_from_file(PageOffset offset, PageData& data);

public:
    DiskManager(const string& filename);

    // Metadata persistence keepers
    void save_dm();
    void load_dm();

    // CRUD
    PageId create_page();
    void write_page(
        PageId page_id,
        const PageData& data
    );
    bool read_page(
        PageId page_id,
        PageData& data
    );
    void delete_page(PageId page_id);

    // testing
    void print_metadata() const;
};