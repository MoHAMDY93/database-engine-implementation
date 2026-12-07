#include "Storage/Page/page.h"
#include <new>

Page::Page(uint32_t page_id) {
    // clear the page
    memset(data.data(), 0, PAGE_SIZE);

    // initialize the header
    new (reinterpret_cast<PageHeader*>(data.data())) PageHeader{
        page_id, 0, PAGE_SIZE, 0
    }; 
}

uint32_t Page::get_page_id() {
    return get_header()->page_id;
}

array<uint8_t, PAGE_SIZE> Page::get_data() {
    return data;
}

uint16_t Page::insert_tuple(Tuple tuple) {
    
    // check if there is enough space for the tuple in this page
    /* 
    * Required memory in the page would be :
    *   tuple_size + slot_size
    * Free memory in the page :
    *   page_offset_pointer - [#slot * slot_size + header_size] 
    */
    uint32_t tuple_size = tuple.get_tuble_size();
    auto* header = get_header();
    
    if (!header) {
        throw runtime_error("Header is nullptr !!");
    }

    uint16_t num_of_slots = header->num_of_tuples;
    uint32_t slot_size = sizeof(Slot);
    uint32_t used_slots = num_of_slots * slot_size;
    uint32_t used_space = sizeof(PageHeader) + used_slots;

    uint32_t available_space = header->offest_pointer - used_space;
    if (available_space < tuple_size + slot_size) {
        cout << "There is no enough space in this page { " << header->page_id << " }\n";
        return UINT16_MAX;
    }

    // serialize the tuple and add it to the page
    header->offest_pointer -= tuple_size;
    tuple.serialize_tuple(data.data() + header->offest_pointer);
    
    // create a slot for this tuple
    auto* slots = get_slots();
    slots[num_of_slots].offest = header->offest_pointer;
    slots[num_of_slots].size = tuple_size;

    // increment the number of tuples
    header->num_of_tuples++;

    return (header->num_of_tuples - 1);
}

bool Page::get_tuple(uint16_t slot_num, Tuple& tuple) {
    /**
     * access the slot
     * fetch the tuple from its offset
     * deserialize this tuple 
     */
    auto* header = get_header();
    if (!header) {
        throw runtime_error("Header is nullptr !!");
    }
    auto* slots = get_slots();
    uint16_t offset = slots[slot_num].offest;
    uint16_t size = slots[slot_num].size;
    
    tuple.deserialize_tuple(data.data() + offset);

    if (tuple.get_is_deleted()) {
        cout << "This tuple is deleted !!\n";
        return false;
    }

    return true;
} 

bool Page::delete_tuple(uint16_t slot_num) {
    /**
     * access the slot
     * fetch the tuple from its offset
     * mark it as deleted 
     * serialize it backe into the page 
     * mak the slot as deleted
     * update header data
     */
    auto* header = get_header();
    if (!header) {
        throw runtime_error("Header is nullptr !!");
    }
    auto* slots = get_slots();
    uint16_t offset = slots[slot_num].offest;
    
    Tuple dummy({});
    dummy.deserialize_tuple(data.data() + offset);

    if (dummy.get_is_deleted()) {
        cout << "This tuple is already deleted !!\n";
        return false;
    }
    
    dummy.mark_as_deleted();
    dummy.serialize_tuple(data.data() + offset);
    
    slots[slot_num].is_deleted = true;
    

    header->num_of_deleted_tuples++;
    
    return true;
}

uint16_t Page::update_tuple(uint16_t slot_num, Tuple new_tuple) {
    auto* header = get_header();
    if (!header) {
        throw runtime_error("Header is nullptr !!");
    }

    if (slot_num >= header->num_of_tuples) {
        cout << "Invalid slot number: " << slot_num << '\n';
        return UINT16_MAX;
    }

    auto* slots = get_slots();
    if (slots[slot_num].is_deleted) {
        cout << "Cannot update a deleted tuple !!\n";
        return UINT16_MAX;
    }

    uint16_t offset = slots[slot_num].offest;
    uint16_t old_tuple_size = slots[slot_num].size;
    uint16_t new_tuple_size = new_tuple.get_tuble_size();

    if (new_tuple_size > old_tuple_size) {
        uint16_t new_slot_num = insert_tuple(new_tuple);
        if (new_slot_num == UINT16_MAX) {
            return UINT16_MAX;
        }

        delete_tuple(slot_num);
        return new_slot_num;
    }

    new_tuple.serialize_tuple(data.data() + offset);
    slots[slot_num].size = new_tuple_size;
    return slot_num;
}

// int main() {
//     Page page(5);
//     assert(page.get_page_id() == 5);
//     cout << "page id: " << page.get_page_id() << '\n';

//     // Insert an original tuple.
//     vector<Field> original_fields{
//         Field(FieldType::TYPE_INT, 10),
//         Field(FieldType::TYPE_DOUBLE, 12.6)
//     };
//     Tuple original(original_fields);

//     uint16_t slot_0 = page.insert_tuple(original);
//     cout << "inserted at slot: " << slot_0 << '\n';

//     cout << "\nBefore update:\n";
//     Tuple current({});
//     page.get_tuple(slot_0, current);
//     current.print_tuple();

//     // Update with a smaller tuple. It should remain at slot 0.
//     vector<Field> smaller_fields{Field(FieldType::TYPE_INT, 25)};
//     Tuple smaller(smaller_fields);

//     uint16_t smaller_slot = page.update_tuple(slot_0, smaller);
//     cout << "\nSmaller update slot: " << smaller_slot << '\n';

//     current = Tuple({});
//     page.get_tuple(smaller_slot, current);
//     current.print_tuple();

//     // Update with a larger tuple. It should be inserted at a new slot
//     // and the old slot should be marked deleted.
//     vector<Field> larger_fields{
//         Field(FieldType::TYPE_INT, 99),
//         Field(FieldType::TYPE_DOUBLE, 42.75),
//         Field(FieldType::TYPE_BOOL, true)
//     };
//     Tuple larger(larger_fields);

//     uint16_t larger_slot = page.update_tuple(smaller_slot, larger);
//     cout << "\nLarger update new slot: " << larger_slot << '\n';

//     current = Tuple({});
//     page.get_tuple(larger_slot, current);
//     cout << "New tuple:\n";
//     current.print_tuple();

//     cout << "Old tuple after larger update:\n";
//     current = Tuple({});
//     page.get_tuple(smaller_slot, current);

//     cout << "\nDone\n";
//     return 0;
// }