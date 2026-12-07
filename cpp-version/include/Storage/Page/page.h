#pragma once

#include "tuple.h"
#include <array>
#include <cstdint>

constexpr size_t PAGE_SIZE = 4096;

// contains the metadata about the page 
struct PageHeader {
    uint32_t page_id;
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
    array<uint8_t, PAGE_SIZE> data;

    PageHeader* get_header() {
        return reinterpret_cast<PageHeader*>(data.data());
    }

    Slot* get_slots() {
        return reinterpret_cast<Slot*>(data.data() + sizeof(PageHeader));
    }
    
public:
    Page(uint32_t page_id);
    
    // getter;
    uint32_t get_page_id();
    array<uint8_t, PAGE_SIZE> get_data();

    // CRUD operations
    uint16_t insert_tuple(Tuple tuple);
    bool get_tuple(uint16_t slot_num, Tuple& tuple);
    bool delete_tuple(uint16_t slot_num);
    uint16_t update_tuple(uint16_t slot_num, Tuple new_tuple);
};