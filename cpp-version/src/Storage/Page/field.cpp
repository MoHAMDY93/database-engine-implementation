#include "Storage/Page/field.h"
#include <iomanip>

Field::Field(FieldType type, int value) {
    this->field_type = type;
    this->VALUE_INT = value;
    this->size = sizeof(value);
};

Field::Field(FieldType type, double value) {
    this->field_type = type;
    this->VALUE_DOUBLE = value;
    this->size = sizeof(value);
};

Field::Field(FieldType type, bool value) {
    this->field_type = type;
    this->VALUE_BOOL = value;
    this->size = sizeof(value);
};

Field::Field(FieldType type, const char* value) {
    this->field_type = type;
    this->size = strlen(value);
    this->VALUE_STRING = new char(size + 1);
    strcpy((char*)this->VALUE_STRING, value);
};

Field::Field(FieldType type) {
    this->is_null = true;
    this->field_type = type;   

    this->VALUE_BOOL = false;
    this->VALUE_INT = 0;
    this->VALUE_DOUBLE = 0.0;
    this->VALUE_STRING = "";
}


FieldType Field::get_field_type() {
    return this->field_type;
}
int Field::get_field_size() {
    return this->size;
}
bool Field::get_is_null() {
    return this->is_null;
}


int Field::get_value_int() {
    return this->VALUE_INT;
}
double Field::get_value_double() {
    return this->VALUE_DOUBLE;
}
bool Field::get_vlaue_bool() {
    return this->VALUE_BOOL;
}
string Field::get_value_string() {
    return string(this->VALUE_STRING);
}

void Field::print_field() {
    const int VAL_WIDTH = 15;
    
    if(is_null == true){
        cout << left << setw(VAL_WIDTH) << "NULL";
        cout << " | ";
        return;
    }
    switch (field_type) {
        case FieldType::TYPE_INT:   std::cout << std::left << std::setw(VAL_WIDTH) << VALUE_INT;   break;
        case FieldType::TYPE_DOUBLE: std::cout << std::left << std::setw(VAL_WIDTH) << VALUE_DOUBLE; break;
        case FieldType::TYPE_BOOL:  std::cout << std::left << std::setw(VAL_WIDTH) << (VALUE_BOOL ? "true" : "false"); break;
        case FieldType::TYPE_STRING: std::cout << std::left << std::setw(VAL_WIDTH) << (VALUE_STRING ? VALUE_STRING : "[EMPTY]"); break;
        default:         std::cout << std::left << std::setw(VAL_WIDTH) << "??"; break;
    }
    std::cout << " | ";
}

void Field::serialize_field(uint8_t* buffer) {
    // we keep the first byte for the field type
    int offset{1};

    // is_null
    memcpy(buffer + offset, &is_null, sizeof(is_null));
    offset += sizeof(is_null);
    
    // size
    memcpy(buffer + offset, &size, sizeof(size));
    offset += sizeof(size);

    // serialze the value
    switch (field_type) {
    case FieldType::TYPE_BOOL:
        buffer[0] = 'B';
        memcpy(buffer + offset, &VALUE_BOOL, sizeof(VALUE_BOOL));
        offset += sizeof(VALUE_BOOL);
        break;
    
    case FieldType::TYPE_INT:
        buffer[0] = 'I';
        memcpy(buffer + offset, &VALUE_INT, sizeof(VALUE_INT));
        offset += sizeof(VALUE_INT);
        break;
    
    case FieldType::TYPE_DOUBLE:
        buffer[0] = 'D';
        memcpy(buffer + offset, &VALUE_DOUBLE, sizeof(VALUE_DOUBLE));
        offset += sizeof(VALUE_DOUBLE);
        break;
    
    case FieldType::TYPE_STRING:
        buffer[0] = 'S';
        memcpy(buffer + offset, VALUE_STRING, sizeof(VALUE_STRING));
        buffer[offset + size] = '\0';
        offset += size;
        break;
    
    default:
        break;
    }
}

void Field::deserialize_field(uint8_t* buffer) {
    char type = buffer[0];
    int offset{1};

    // load is_null
    memcpy(&is_null, buffer + offset, sizeof(is_null));
    offset += sizeof(is_null);

    // load size
    memcpy(&size, buffer + offset, sizeof(size));
    offset += sizeof(size);

    // load value
    switch (type) {
    case 'B':
        field_type = FieldType::TYPE_BOOL;
        memcpy(&VALUE_BOOL, buffer + offset, sizeof(VALUE_BOOL));
        offset += sizeof(VALUE_BOOL);
        break;
    
    case 'I':
        field_type = FieldType::TYPE_INT;
        memcpy(&VALUE_INT, buffer + offset, sizeof(VALUE_INT));
        offset += sizeof(VALUE_INT);
        break;

    case 'D':
        field_type = FieldType::TYPE_DOUBLE;
        memcpy(&VALUE_DOUBLE, buffer + offset, sizeof(VALUE_DOUBLE));
        offset += sizeof(VALUE_DOUBLE);
        break;

    case 'S':
        field_type = FieldType::TYPE_STRING;
        VALUE_STRING = new char[size + 1];
        memcpy((void *)VALUE_STRING, buffer + offset, size);
        ((char*) VALUE_STRING)[size] = '\0';
        offset += size;
        break;

    default:
        break;
    }
}

int Field::get_serialized_size() const {
    return sizeof(field_type) + sizeof(is_null) + sizeof(size) + size;
}

// int main() {
//     // test
//     {       
//         cout << "Before serialization:\n";
//         FieldType type = FieldType::TYPE_STRING;
//         const char* name = "mohamed";
//         Field f(type, name);
//         f.print_field();
//         cout << "\n----------------------\n";
//         // serialization
//         char* buffer = new char[100];
//         f.serialize_field(buffer);
//         // deserialization
//         cout << "after sreialzation:\n";
//         Field new_f = Field(FieldType::TYPE_INT);
//         new_f.deserialize_field(buffer);
//         new_f.print_field();
//     }
// }