#include "Storage/Page/tuple.h"

Tuple::Tuple(vector<Field> fields) {
    for (auto&f : fields) {
        this->fields.push_back(f);
        this->size += f.get_serialized_size();
    }
}


bool Tuple::get_is_deleted() {
    return this->is_deleted;
};
int Tuple::get_tuble_size() {
    int serialized_field_size = 0;
    for (const auto& field : fields) {
        serialized_field_size += field.get_serialized_size();
    }

    return sizeof(is_deleted) + sizeof(size) + serialized_field_size;
};
vector<Field> Tuple::get_tuple_fields() {
    return this->fields;
};

void Tuple::print_tuple() {
    cout<< "is deleted: " << get_is_deleted() << '\n';
    cout<< "tuple size: "<< size << '\n';
    cout << "| ";
    for (auto& field : this->fields)
        field.print_field();
    cout << '\n';
}

void Tuple::mark_as_deleted() {
    this->is_deleted = true;
}

void Tuple::serialize_tuple(uint8_t* buffer) {
    int offset{0};

    // serialize the contents of the tuple one by one
    // 1) is_deleted
    memcpy(buffer + offset, &is_deleted, sizeof(is_deleted));
    offset += sizeof(is_deleted);
    
    // 2) size
    memcpy(buffer + offset, &size, sizeof(size));
    offset += sizeof(size);
    
    // 3) fields
    for (auto& field : fields) {
        field.serialize_field(buffer + offset);
        offset += field.get_serialized_size();
    }
}

void Tuple::deserialize_tuple(uint8_t* buffer) {
    int offset{0};
    
    // load is_deleted
    memcpy(&is_deleted, buffer + offset, sizeof(is_deleted));
    offset += sizeof(is_deleted);

    // load size
    memcpy(&size, buffer + offset, sizeof(size));
    offset += sizeof(size);

    // then deserialize each field
    fields.clear();
    while (offset < size) {
        Field f(FieldType::TYPE_INT);
        f.deserialize_field(buffer + offset);
        offset += f.get_serialized_size();
        fields.push_back(f);
    } 
}


// int main() {
//     vector<Field> fields{Field(FieldType::TYPE_INT, 10), Field(FieldType::TYPE_DOUBLE, 12.6)};
//     Tuple tuple(fields);
//     int sz = 0;
//     for (auto& f : fields) sz += f.get_serialized_size();
//     assert(sz == tuple.get_tuble_size());
//     cout << "t-size: " << tuple.get_tuble_size() << endl;   
//     tuple.mark_as_deleted(); 
//     tuple.print_tuple();

//     cout << "Testing serialization:\n";
//     array<uint8_t, 100> buffer;
//     tuple.serialize_tuple(buffer.data());
//     Tuple dummy({});
//     dummy.deserialize_tuple(buffer.data());
//     dummy.print_tuple();
// }