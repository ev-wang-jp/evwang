#include "ast.h"

namespace wlang {

int Type::size() const {
    switch (kind) {
        case TypeKind::U8: case TypeKind::W8:  return 1;
        case TypeKind::U16: case TypeKind::W16: return 2;
        case TypeKind::U32: case TypeKind::W32: return 4;
        case TypeKind::U64: case TypeKind::W64: return 8;
        case TypeKind::F32: return 4;
        case TypeKind::F64: return 8;
        case TypeKind::Str: case TypeKind::Ptr: return 8;
        case TypeKind::Obj: return 4;
        case TypeKind::Void: return 0;
    }
    return 4;
}

std::string Type::name() const {
    switch (kind) {
        case TypeKind::U8: return "u8";  case TypeKind::U16: return "u16";
        case TypeKind::U32: return "u32"; case TypeKind::U64: return "u64";
        case TypeKind::W8: return "w8";  case TypeKind::W16: return "w16";
        case TypeKind::W32: return "w32"; case TypeKind::W64: return "w64";
        case TypeKind::F32: return "f32"; case TypeKind::F64: return "f64";
        case TypeKind::Str: return "wstring";
        case TypeKind::Ptr: return "wptr";
        case TypeKind::Obj: return objName;
        case TypeKind::Void: return "wvoid";
    }
    return "u32";
}

std::string Type::cname() const {
    switch (kind) {
        case TypeKind::U8: return "uint8_t";   case TypeKind::U16: return "uint16_t";
        case TypeKind::U32: return "uint32_t"; case TypeKind::U64: return "uint64_t";
        case TypeKind::W8: return "int8_t";    case TypeKind::W16: return "int16_t";
        case TypeKind::W32: return "int32_t";  case TypeKind::W64: return "int64_t";
        case TypeKind::F32: return "float";    case TypeKind::F64: return "double";
        case TypeKind::Str: return "char*";
        case TypeKind::Ptr: return "void*";
        case TypeKind::Obj: return objName;
        case TypeKind::Void: return "void";
    }
    return "uint32_t";
}

} // namespace wlang