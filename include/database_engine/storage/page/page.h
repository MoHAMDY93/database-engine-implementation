#pragma once

#include "database_engine/constants.h"
#include "database_engine/storage/page/tuple.h"
#include <cstdint>

// contains the metadata about the page 
struct PageHeader {
    PageId page_id;
    uint16_t num_of_tuples;
    uint16_t offest_pointer;
    uint16_t num_of_deleted_tuples;
}; 

struct Slot {
    uint16_t offest;
    uint16_t size;
    bool is_deleted{false};
};

class Page {
private:
    PageData data;

    PageHeader* get_header() {
        return reinterpret_cast<PageHeader*>(data.data());
    }

    Slot* get_slots() {
        return reinterpret_cast<Slot*>(data.data() + sizeof(PageHeader));
    }
    
public:
    Page(PageId page_id);
    
    // getter;
    PageId get_page_id();
    PageData get_data();

    // CRUD operations
    uint16_t insert_tuple(Tuple tuple);
    bool get_tuple(uint16_t slot_num, Tuple& tuple);
    bool delete_tuple(uint16_t slot_num);
    uint16_t update_tuple(uint16_t slot_num, Tuple new_tuple);
};