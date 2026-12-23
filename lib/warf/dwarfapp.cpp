//
// Created by 25137 on 2026/9/26.
//

#include "dwarfapp.h"

extern "C" {
#include <libdwarf.h>
#include <dwarf.h>
}

#include <cstdio>
#include <map>
#include <stdexcept>
#include <vector>

// ---------------------------------------------------------------
// 说明：本工程自带的 libdwarf 为 0.9.0 老版本，API 与现代版不同。
// 以下按 0.9.0 的真实签名编写：
//   dwarf_init_path(..., DW_GROUPNUMBER_ANY, ...)
//   dwarf_next_cu_header_d(dbg, is_info, ...)
//   dwarf_siblingof_b / dwarf_child / dwarf_tag
//   dwarf_attr + dwarf_whatform + dwarf_formstring / dwarf_formflag / dwarf_formudata
//   dwarf_formblock + dwarf_global_formref_b + dwarf_offdie_b
// 返回值约定：DW_DLV_OK=0, DW_DLV_NO_ENTRY=-1, DW_DLV_ERROR=1
// ---------------------------------------------------------------
namespace {

constexpr Dwarf_Bool IS_INFO = 1;   // 遍历 .debug_info

// ---------- 基础属性读取 ----------

std::string attrString(Dwarf_Debug dbg, Dwarf_Die die,
                       Dwarf_Half attrnum, Dwarf_Error* err)
{
    Dwarf_Attribute attr = nullptr;
    if (dwarf_attr(die, attrnum, &attr, err) != DW_DLV_OK || !attr) {
        return std::string();
    }
    std::string result;
    Dwarf_Half form = 0;
    if (dwarf_whatform(attr, &form, err) == DW_DLV_OK
        && (form == DW_FORM_string || form == DW_FORM_strp)) {
        char* s = nullptr;
        if (dwarf_formstring(attr, &s, err) == DW_DLV_OK && s) {
            result = s;
            dwarf_dealloc(dbg, s, DW_DLA_STRING);
        }
    }
    dwarf_dealloc_attribute(attr);
    return result;
}

// 读取 DIE 上一个整数属性（data/udata/sdata 形式）
bool getUIntAttr(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Half attrnum,
                 Dwarf_Unsigned* out, Dwarf_Error* err)
{
    Dwarf_Attribute a = nullptr;
    if (dwarf_attr(die, attrnum, &a, err) != DW_DLV_OK || !a) {
        return false;
    }
    Dwarf_Half form = 0;
    dwarf_whatform(a, &form, err);
    bool ok = false;
    if (form == DW_FORM_data1 || form == DW_FORM_data2
        || form == DW_FORM_data4 || form == DW_FORM_data8
        || form == DW_FORM_udata || form == DW_FORM_sdata) {
        if (dwarf_formudata(a, out, err) == DW_DLV_OK) {
            ok = true;
        }
    }
    dwarf_dealloc_attribute(a);
    return ok;
}

// 取 die 的 DW_AT_type 指向的类型 DIE（跨 CU 也支持）。返回的 DIE 由调用方 dealloc。
static Dwarf_Die getTypeDie(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err)
{
    Dwarf_Attribute a = nullptr;
    if (dwarf_attr(die, DW_AT_type, &a, err) != DW_DLV_OK || !a) {
        return nullptr;
    }
    Dwarf_Off off = 0;
    Dwarf_Bool isInfo = 0;
    int rc = dwarf_global_formref_b(a, &off, &isInfo, err);
    dwarf_dealloc_attribute(a);
    if (rc != DW_DLV_OK) {
        return nullptr;
    }
    Dwarf_Die td = nullptr;
    if (dwarf_offdie_b(dbg, off, isInfo, &td, err) != DW_DLV_OK) {
        return nullptr;
    }
    return td;
}

// 穿透 typedef / const / volatile 取到底层类型 DIE；返回的 DIE 由调用者释放。
Dwarf_Die resolveType(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err)
{
    Dwarf_Die cur = die;
    int guard = 0;
    while (cur && guard++ < 16) {
        Dwarf_Half tag = 0;
        if (dwarf_tag(cur, &tag, err) != DW_DLV_OK) {
            break;
        }
        if (tag == DW_TAG_typedef || tag == DW_TAG_const_type
            || tag == DW_TAG_volatile_type || tag == DW_TAG_restrict_type) {
            Dwarf_Die nxt = getTypeDie(dbg, cur, err);
            if (cur != die && cur) {
                dwarf_dealloc(dbg, cur, DW_DLA_DIE);
            }
            cur = nxt;
        } else {
            break;
        }
    }
    return cur;
}

// ---------- 类型展开 ----------

std::string describeType(Dwarf_Debug dbg, Dwarf_Die die,
                         Dwarf_Error* err, int depth);

// 数组维度，如 [8][16]（遍历 DW_TAG_subrange_type 子 DIE）
std::string arrayDims(Dwarf_Debug dbg, Dwarf_Die arrayDie, Dwarf_Error* err, int depth)
{
    std::string dims;
    Dwarf_Die c = nullptr;
    if (dwarf_child(arrayDie, &c, err) != DW_DLV_OK || !c) {
        return dims;
    }
    Dwarf_Die cur = c;
    while (cur) {
        Dwarf_Half tag = 0;
        dwarf_tag(cur, &tag, err);
        if (tag == DW_TAG_subrange_type) {
            Dwarf_Unsigned count = 0;
            Dwarf_Unsigned ub = 0;
            std::string n;
            if (getUIntAttr(dbg, cur, DW_AT_count, &count, err)) {
                n = "[" + std::to_string(count) + "]";
            } else if (getUIntAttr(dbg, cur, DW_AT_upper_bound, &ub, err)) {
                n = "[" + std::to_string(ub + 1) + "]";
            } else {
                n = "[]";
            }
            dims += n;
        }
        Dwarf_Die next = nullptr;
        int r = dwarf_siblingof_b(dbg, cur, IS_INFO, &next, err);
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
        cur = next;
        if (r != DW_DLV_OK) {
            break;
        }
    }
    if (cur) {
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
    }
    return dims;
}

// 解码 DWARF ULEB128 变长整数（最多 10 字节，超出视为非法）
bool decodeUleb128(const unsigned char* data, size_t len, uint64_t* out)
{
    uint64_t value = 0;
    unsigned shift = 0;
    for (size_t i = 0; i < len && i < 10; ++i) {
        const unsigned char b = data[i];
        value |= static_cast<uint64_t>(b & 0x7f) << shift;
        if ((b & 0x80) == 0) {
            if (out) { *out = value; }
            return true;
        }
        shift += 7;
    }
    return false;
}

// 解析 DW_AT_data_member_location 的常量字节偏移。
// ARMCC/Keil 生成的 DWARF 用 DW_FORM_block1 + DW_OP_plus_uconst <ULEB128>，
// 偏移 >= 128 时 ULEB128 占多个字节（例如 MC.SPLL 的 720 = 0x23 d0 05）。
bool evalMemberOffset(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err,
                      uint64_t* out)
{
    Dwarf_Attribute a = nullptr;
    if (dwarf_attr(die, DW_AT_data_member_location, &a, err) != DW_DLV_OK || !a) {
        return false;
    }
    Dwarf_Half form = 0;
    dwarf_whatform(a, &form, err);
    bool ok = false;
    uint64_t val = 0;
    if (form == DW_FORM_data1 || form == DW_FORM_data2
        || form == DW_FORM_data4 || form == DW_FORM_data8
        || form == DW_FORM_udata || form == DW_FORM_sdata) {
        Dwarf_Unsigned v = 0;
        if (dwarf_formudata(a, &v, err) == DW_DLV_OK) {
            val = v;
            ok = true;
        }
    } else if (form == DW_FORM_block || form == DW_FORM_block1
               || form == DW_FORM_block2 || form == DW_FORM_block4
               || form == DW_FORM_exprloc) {
        Dwarf_Block* blk = nullptr;
        if (dwarf_formblock(a, &blk, err) == DW_DLV_OK && blk
            && blk->bl_len > 0 && blk->bl_data) {
            const unsigned char* p =
                reinterpret_cast<const unsigned char*>(blk->bl_data);
            const size_t len = static_cast<size_t>(blk->bl_len);
            if (p[0] == DW_OP_plus_uconst || p[0] == DW_OP_constu) {
                ok = decodeUleb128(p + 1, len - 1, &val);
            } else if (p[0] == DW_OP_const1u && len >= 2) {
                val = p[1];
                ok = true;
            } else if (p[0] == DW_OP_const2u && len >= 3) {
                val = static_cast<uint64_t>(p[1])
                    | (static_cast<uint64_t>(p[2]) << 8);
                ok = true;
            } else if (p[0] == DW_OP_const4u && len >= 5) {
                val = 0;
                for (size_t i = 4; i >= 1; --i) {
                    val = (val << 8) | p[i];
                }
                ok = true;
            } else if (p[0] == DW_OP_const8u && len >= 9) {
                val = 0;
                for (size_t i = 8; i >= 1; --i) {
                    val = (val << 8) | p[i];
                }
                ok = true;
            }
            dwarf_dealloc(dbg, blk, DW_DLA_BLOCK);
        }
    }
    dwarf_dealloc_attribute(a);
    if (ok && out) { *out = val; }
    return ok;
}

// 成员偏移（DW_AT_data_member_location：unsigned 形式或常量表达式）
std::string memberOffset(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err)
{
    uint64_t val = 0;
    if (!evalMemberOffset(dbg, die, err, &val)) {
        return std::string();
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "@0x%llx", (unsigned long long)val);
    return buf;
}

// 结构体/联合体成员："@0x0 u16 Version; @0x2 u16 ..."
std::string describeMembers(Dwarf_Debug dbg, Dwarf_Die die,
                            Dwarf_Error* err, int depth)
{
    std::string out;
    Dwarf_Die c = nullptr;
    if (dwarf_child(die, &c, err) != DW_DLV_OK || !c) {
        return out;
    }
    Dwarf_Die cur = c;
    while (cur) {
        Dwarf_Half tag = 0;
        dwarf_tag(cur, &tag, err);
        if (tag == DW_TAG_member) {
            std::string mname = attrString(dbg, cur, DW_AT_name, err);
            Dwarf_Die td = getTypeDie(dbg, cur, err);
            std::string mt = td ? describeType(dbg, td, err, depth + 1) : "";
            if (td) {
                dwarf_dealloc(dbg, td, DW_DLA_DIE);
            }
            std::string off = memberOffset(dbg, cur, err);
            std::string seg;
            if (!off.empty()) { seg += off + " "; }
            if (!mt.empty())  { seg += mt + " "; }
            if (!mname.empty()) { seg += mname; }
            if (!seg.empty()) {
                if (!out.empty()) { out += "; "; }
                out += seg;
            }
        }
        Dwarf_Die next = nullptr;
        int r = dwarf_siblingof_b(dbg, cur, IS_INFO, &next, err);
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
        cur = next;
        if (r != DW_DLV_OK) {
            break;
        }
    }
    if (cur) {
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
    }
    return out;
}

// 枚举成员："A=0, B=1"
std::string describeEnumerators(Dwarf_Debug dbg, Dwarf_Die die,
                                Dwarf_Error* err)
{
    std::string out;
    Dwarf_Die c = nullptr;
    if (dwarf_child(die, &c, err) != DW_DLV_OK || !c) {
        return out;
    }
    Dwarf_Die cur = c;
    while (cur) {
        Dwarf_Half tag = 0;
        dwarf_tag(cur, &tag, err);
        if (tag == DW_TAG_enumerator) {
            std::string n = attrString(dbg, cur, DW_AT_name, err);
            Dwarf_Unsigned v = 0;
            getUIntAttr(dbg, cur, DW_AT_const_value, &v, err);
            std::string seg = n + "=" + std::to_string(v);
            if (!out.empty()) { out += ", "; }
            out += seg;
        }
        Dwarf_Die next = nullptr;
        int r = dwarf_siblingof_b(dbg, cur, IS_INFO, &next, err);
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
        cur = next;
        if (r != DW_DLV_OK) {
            break;
        }
    }
    if (cur) {
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
    }
    return out;
}

// 核心：把类型 DIE 展开为可读字符串，结构体/联合体递归展开成员，直到基本类型。
std::string describeType(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err, int depth)
{
    if (!die || depth > 12) {
        return std::string();
    }
    Dwarf_Half tag = 0;
    dwarf_tag(die, &tag, err);
    std::string name = attrString(dbg, die, DW_AT_name, err);

    switch (tag) {
        case DW_TAG_base_type:          // int、double、unsigned char ...
            return name.empty() ? "(base)" : name;

        case DW_TAG_pointer_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = describeType(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b + "*";
        }
        case DW_TAG_reference_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = describeType(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b + "&";
        }
        case DW_TAG_const_type:
        case DW_TAG_volatile_type: {
            const char* q = (tag == DW_TAG_const_type) ? "const " : "volatile ";
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = describeType(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return std::string(q) + b;
        }
        case DW_TAG_typedef: {
            // 保留 typedef 名，同时展开到底层基本类型，如 "u16 (=unsigned short)"
            Dwarf_Die t = getTypeDie(dbg, die, err);
            if (t) {
                std::string base = describeType(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
                if (name.empty()) {
                    return base;
                }
                if (!base.empty() && base != name) {
                    return name + " (=" + base + ")";
                }
            }
            return name;
        }
        case DW_TAG_structure_type:
        case DW_TAG_union_type: {
            std::string s = name.empty()
                            ? ((tag == DW_TAG_structure_type) ? "struct" : "union")
                            : name;
            std::string m = describeMembers(dbg, die, err, depth);
            if (!m.empty()) {
                s += " { " + m + " }";
            }
            return s;
        }
        case DW_TAG_array_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = describeType(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b + arrayDims(dbg, die, err, depth);
        }
        case DW_TAG_enumeration_type: {
            std::string s = name.empty() ? "enum" : name;
            std::string m = describeEnumerators(dbg, die, err);
            if (!m.empty()) {
                s += " { " + m + " }";
            }
            return s;
        }
        default:
            if (!name.empty()) {
                return name;
            }
            {   // 无名类型：追底层类型
                Dwarf_Die t = getTypeDie(dbg, die, err);
                if (t) {
                    std::string b = describeType(dbg, t, err, depth + 1);
                    dwarf_dealloc(dbg, t, DW_DLA_DIE);
                    return b;
                }
            }
            return std::string();
    }
}

// 生成 C 原生类型签名（参照 J-Scope Select Symbols 对话框）：
//   typedef u8 -> unsigned char
//   volatile u16 -> volatile unsigned short
//   const u16[256] -> const unsigned short[256]
//   typedef ENCODER_STRUCT -> struct ENCODER_STRUCT
//   float* -> float*
// 与 describeType 的区别：不展开结构体成员，typedef 不保留别名。
std::string typeSignature(Dwarf_Debug dbg, Dwarf_Die die,
                          Dwarf_Error* err, int depth)
{
    if (!die || depth > 20) {
        return std::string();
    }
    Dwarf_Half tag = 0;
    dwarf_tag(die, &tag, err);

    switch (tag) {
        case DW_TAG_const_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return "const " + b;
        }
        case DW_TAG_volatile_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return "volatile " + b;
        }
        case DW_TAG_restrict_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b;   // restrict 在 C 中极少用于全局变量，忽略
        }
        case DW_TAG_typedef: {
            // 穿透 typedef，不保留用户别名（u8 → unsigned char）。
            // 但匿名结构体/联合体（typedef struct {…} MOTOR_STRUCT;）
            // 在 DWARF 中 struct DIE 无 DW_AT_name，此时用 typedef 名补前缀：
            // "struct MOTOR_STRUCT"。
            std::string tname = attrString(dbg, die, DW_AT_name, err);
            Dwarf_Die t = getTypeDie(dbg, die, err);
            if (t) {
                Dwarf_Half ttag = 0;
                dwarf_tag(t, &ttag, err);
                std::string b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
                if (!b.empty()) {
                    if ((b == "struct" || b == "union" || b == "enum")
                        && !tname.empty()) {
                        return b + " " + tname;
                    }
                    return b;
                }
                if ((ttag == DW_TAG_structure_type || ttag == DW_TAG_union_type
                     || ttag == DW_TAG_enumeration_type) && !tname.empty()) {
                    const char* kw = (ttag == DW_TAG_structure_type) ? "struct "
                                   : (ttag == DW_TAG_union_type) ? "union " : "enum ";
                    return std::string(kw) + tname;
                }
            }
            return tname;
        }
        case DW_TAG_base_type: {
            return attrString(dbg, die, DW_AT_name, err);
        }
        case DW_TAG_structure_type:
        case DW_TAG_union_type: {
            std::string name = attrString(dbg, die, DW_AT_name, err);

            if (name.empty())
            {
                return {};
            }
           else return (tag == DW_TAG_structure_type ? "struct" : "union ") + name;
        }
        case DW_TAG_enumeration_type: {
            std::string name = attrString(dbg, die, DW_AT_name, err);
            if (name.empty()) {
                return "enum";
            }
            return "enum " + name;
        }
        case DW_TAG_pointer_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b + "*";
        }
        case DW_TAG_reference_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b + "&";
        }
        case DW_TAG_array_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            std::string b;
            if (t) {
                b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return b + arrayDims(dbg, die, err, depth);
        }
        default: {
            std::string name = attrString(dbg, die, DW_AT_name, err);
            if (!name.empty()) {
                return name;
            }
            Dwarf_Die t = getTypeDie(dbg, die, err);
            if (t) {
                std::string b = typeSignature(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
                return b;
            }
            Dwarf_Die _t = getTypeDie(dbg, die, err);
            if (!_t) {
                return std::string();
            }
            std::string _name = attrString(dbg, _t, DW_AT_name, err);
            dwarf_dealloc(dbg, _t, DW_DLA_DIE);
            return name;
        }
    }
}

// 顶层类型名（只取类型 DIE 的名字，不展开）：MOTORCONTROL_STRUCT、uint32_t、char* ...
std::string topTypeName(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err)
{
    Dwarf_Die t = getTypeDie(dbg, die, err);
    if (!t) {
        return std::string();
    }
    std::string name = attrString(dbg, t, DW_AT_name, err);
    dwarf_dealloc(dbg, t, DW_DLA_DIE);
    return name;
}

// ---------- 地址 ----------

uint64_t decodeGlobalAddress(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err)
{
    Dwarf_Attribute attr = nullptr;
    if (dwarf_attr(die, DW_AT_location, &attr, err) != DW_DLV_OK || !attr) {
        return 0;
    }
    uint64_t addr = 0;
    Dwarf_Half form = 0;
    if (dwarf_whatform(attr, &form, err) == DW_DLV_OK) {
        if (form == DW_FORM_block || form == DW_FORM_block1
            || form == DW_FORM_block2 || form == DW_FORM_block4
            || form == DW_FORM_exprloc) {
            Dwarf_Block* blk = nullptr;
            if (dwarf_formblock(attr, &blk, err) == DW_DLV_OK && blk
                && blk->bl_len >= 2 && blk->bl_data) {
                const unsigned char* p =
                    reinterpret_cast<const unsigned char*>(blk->bl_data);
                if (p[0] == DW_OP_addr) {   // 0x03
                    // 只取紧跟 DW_OP_addr 的目标地址字节（小端），不把后续
                    // 表达式操作码混进高位；地址宽度取 ELF 头中的地址大小
                    Dwarf_Half addrSize = 4;
                    if (dwarf_get_address_size(dbg, &addrSize, err) != DW_DLV_OK
                        || addrSize == 0 || addrSize > sizeof(uint64_t)) {
                        addrSize = 4;
                    }
                    size_t n = static_cast<size_t>(blk->bl_len) - 1;
                    if (n > addrSize) { n = addrSize; }
                    for (size_t i = n; i > 0; --i) {
                        addr = (addr << 8) | p[i];
                    }
                }
                dwarf_dealloc(dbg, blk, DW_DLA_BLOCK);
            }
        } else if (form == DW_FORM_addr) {
            Dwarf_Addr a = 0;
            if (dwarf_formaddr(attr, &a, err) == DW_DLV_OK) {
                addr = a;
            }
        }
    }
    dwarf_dealloc_attribute(attr);
    return addr;
}

// ---------- 类型大小 / 数组 / 结构体成员（用于界面展示）----------

// 递归计算某个类型 DIE 的字节大小。
// 优先取 DW_AT_byte_size；数组按 元素大小×各维度上界累乘；指针按 4 字节处理。
uint64_t typeByteSize(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err, int depth)
{
    if (!die || depth > 12) {
        return 0;
    }
    Dwarf_Unsigned bs = 0;
    if (dwarf_bytesize(die, &bs, err) == DW_DLV_OK && bs > 0) {
        return bs;
    }
    Dwarf_Half tag = 0;
    dwarf_tag(die, &tag, err);
    switch (tag) {
        case DW_TAG_pointer_type:       // 指针按地址大小，ARM 32 位取 4
            return 4;
        case DW_TAG_typedef:
        case DW_TAG_const_type:
        case DW_TAG_volatile_type: {
            Dwarf_Die t = getTypeDie(dbg, die, err);
            uint64_t s = 0;
            if (t) {
                s = typeByteSize(dbg, t, err, depth + 1);
                dwarf_dealloc(dbg, t, DW_DLA_DIE);
            }
            return s;
        }
        case DW_TAG_array_type: {
            Dwarf_Die elem = getTypeDie(dbg, die, err);
            uint64_t elemSize = 0;
            if (elem) {
                elemSize = typeByteSize(dbg, elem, err, depth + 1);
                dwarf_dealloc(dbg, elem, DW_DLA_DIE);
            }
            Dwarf_Die c = nullptr;
            uint64_t count = 1;
            if (dwarf_child(die, &c, err) == DW_DLV_OK && c) {
                Dwarf_Die cur = c;
                while (cur) {
                    Dwarf_Half t2 = 0;
                    dwarf_tag(cur, &t2, err);
                    if (t2 == DW_TAG_subrange_type) {
                        Dwarf_Unsigned n = 0;
                        if (getUIntAttr(dbg, cur, DW_AT_count, &n, err)) {
                            count *= n;
                        } else {
                            Dwarf_Unsigned ub = 0;
                            if (getUIntAttr(dbg, cur, DW_AT_upper_bound, &ub, err)) {
                                count *= (ub + 1);
                            }
                        }
                    }
                    Dwarf_Die next = nullptr;
                    int r = dwarf_siblingof_b(dbg, cur, IS_INFO, &next, err);
                    dwarf_dealloc(dbg, cur, DW_DLA_DIE);
                    cur = next;
                    if (r != DW_DLV_OK) {
                        break;
                    }
                }
                if (cur) {
                    dwarf_dealloc(dbg, cur, DW_DLA_DIE);
                }
            }
            return elemSize * count;
        }
        default:
            return 0;
    }
}

// 数组总元素个数（多维数组按各维度上界累乘）
uint64_t arrayElementCount(Dwarf_Debug dbg, Dwarf_Die arrayDie, Dwarf_Error* err)
{
    uint64_t count = 1;
    Dwarf_Die c = nullptr;
    if (dwarf_child(arrayDie, &c, err) != DW_DLV_OK || !c) {
        return count;
    }
    Dwarf_Die cur = c;
    while (cur) {
        Dwarf_Half tag = 0;
        dwarf_tag(cur, &tag, err);
        if (tag == DW_TAG_subrange_type) {
            Dwarf_Unsigned n = 0;
            if (getUIntAttr(dbg, cur, DW_AT_count, &n, err)) {
                count *= n;
            } else {
                Dwarf_Unsigned ub = 0;
                if (getUIntAttr(dbg, cur, DW_AT_upper_bound, &ub, err)) {
                    count *= (ub + 1);
                }
            }
        }
        Dwarf_Die next = nullptr;
        int r = dwarf_siblingof_b(dbg, cur, IS_INFO, &next, err);
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
        cur = next;
        if (r != DW_DLV_OK) {
            break;
        }
    }
    if (cur) {
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
    }
    return count;
}

// 取成员字节偏移（DW_AT_data_member_location）
uint64_t memberByteOffset(Dwarf_Debug dbg, Dwarf_Die die, Dwarf_Error* err)
{
    uint64_t off = 0;
    evalMemberOffset(dbg, die, err, &off);
    return off;
}

// 收集结构体/联合体的直接成员（不递归嵌套成员）
void collectStructMembers(Dwarf_Debug dbg, Dwarf_Die structDie, Dwarf_Error* err,
                          std::vector<VarMemberInfo>& out, int depth = 0)
{
    if (depth > 16) {
        return;
    }
    Dwarf_Die c = nullptr;
    if (dwarf_child(structDie, &c, err) != DW_DLV_OK || !c) {
        return;
    }
    Dwarf_Die cur = c;
    while (cur) {
        Dwarf_Half tag = 0;
        dwarf_tag(cur, &tag, err);
        if (tag == DW_TAG_member) {
            VarMemberInfo mi;
            mi.name   = attrString(dbg, cur, DW_AT_name, err);
            mi.offset = memberByteOffset(dbg, cur, err);
            Dwarf_Die td = getTypeDie(dbg, cur, err);
            if (td) {
                mi.type = typeSignature(dbg, td, err, 0);
                mi.size = typeByteSize(dbg, td, err, 0);
                // 穿透 typedef / const / volatile
                Dwarf_Die teff = resolveType(dbg, td, err);
                Dwarf_Half ttag = 0;
                if (teff && dwarf_tag(teff, &ttag, err) == DW_DLV_OK) {
                    if (ttag == DW_TAG_structure_type
                        || ttag == DW_TAG_union_type) {
                        mi.isStructOrUnion = true;
                        // 递归展开嵌套结构体/联合体（如 MC→Foc→Uq/Ud）
                        collectStructMembers(dbg, teff, err, mi.children, depth + 1);
                    } else if (ttag == DW_TAG_array_type) {
                        // 结构体中的数组成员：展开为 [0] [1] ... 子节点
                        mi.isArray = true;
                        mi.arrayCount = arrayElementCount(dbg, teff, err);
                        Dwarf_Die elemType = getTypeDie(dbg, teff, err);
                        if (elemType) {
                            uint64_t elemSize = typeByteSize(dbg, elemType, err, 0);
                            std::string elemSig = typeSignature(dbg, elemType, err, 0);
                            for (uint64_t i = 0; i < mi.arrayCount; ++i) {
                                VarMemberInfo child;
                                child.name   = mi.name + "[" + std::to_string(i) + "]";
                                child.type   = elemSig;
                                child.size   = elemSize;
                                child.offset = i * elemSize;
                                mi.children.push_back(std::move(child));
                            }
                            dwarf_dealloc(dbg, elemType, DW_DLA_DIE);
                        }
                    }
                }
                if (teff && teff != td) {
                    dwarf_dealloc(dbg, teff, DW_DLA_DIE);
                }
                dwarf_dealloc(dbg, td, DW_DLA_DIE);
            }
            if (!mi.name.empty()) {
                out.push_back(std::move(mi));
            }
        }
        Dwarf_Die next = nullptr;
        int r = dwarf_siblingof_b(dbg, cur, IS_INFO, &next, err);
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
        cur = next;
        if (r != DW_DLV_OK) {
            break;
        }
    }
    if (cur) {
        dwarf_dealloc(dbg, cur, DW_DLA_DIE);
    }
}

// ===== 源文件路径解析（基于 CU 源文件表）=====
// libdwarf 0.9.0：dwarf_srcfiles(cuDie,&files,&count) 取该 CU 源文件表；
// DW_AT_decl_file 从 1 开始，files[] 为 0 基。Keil 的变量定义 DIE 常不发 decl_file，
// 此时退用编译单元源文件作为"变量定义文件"。

// 定位某个 DIE 偏移所属的 CU
const CuInfo* cuForOffset(const std::vector<CuInfo>& cus, Dwarf_Off off)
{
    for (const auto& cu : cus) {
        if (off >= cu.start && off < cu.end) {
            return &cu;
        }
    }
    return nullptr;
}

// 用 DIE 的 DW_AT_decl_file 在该 CU 文件表里查源文件名
std::string fileFromDecl(const CuInfo* cu, Dwarf_Debug dbg, Dwarf_Die die,
                         Dwarf_Error* err)
{
    if (!cu || cu->files.empty()) {
        return std::string();
    }
    Dwarf_Unsigned fidx = 0;
    if (!getUIntAttr(dbg, die, DW_AT_decl_file, &fidx, err)) {
        return std::string();
    }
    if (fidx < 1 || fidx > cu->files.size()) {
        return std::string();
    }
    return cu->files[static_cast<size_t>(fidx) - 1];
}

// 变量定义所在文件：优先 DW_AT_decl_file；Keil 常不发，退用编译单元源文件
std::string variableFile(const CuInfo* cu, Dwarf_Debug dbg, Dwarf_Die die,
                         Dwarf_Error* err)
{
    std::string f = fileFromDecl(cu, dbg, die, err);
    if (!f.empty()) {
        return f;
    }
    if (cu && !cu->cuName.empty()) {
        return cu->compDir.empty() ? cu->cuName
                                   : cu->compDir + "/" + cu->cuName;
    }
    return std::string();
}

// ---------- 主遍历（两遍：先枚举 CU 建文件表，再收集变量）----------

void collectGlobalVariables(    std::vector<CuInfo>& cus,Dwarf_Debug dbg, std::vector<GlobalVariableInfo>& out)
{
    Dwarf_Error err = nullptr;
    std::vector<GlobalVariableInfo> tmp;      // 原始结果
    std::map<std::string, size_t> nameIndex;  // 去重：同名保留有地址的

    // 第一遍：枚举全部 CU，记录偏移范围 + 源文件表 + 编译单元名

    {
        Dwarf_Unsigned cuHeaderLen = 0, typeOffset = 0, nextCu = 0;
        Dwarf_Off abbrevOffset = 0;
        Dwarf_Half version = 0, addressSize = 0, lengthSize = 0;
        Dwarf_Half extensionSize = 0, headerCuType = 0;
        while (true) {
            int rc = dwarf_next_cu_header_d(dbg, IS_INFO, &cuHeaderLen, &version,
                                            &abbrevOffset, &addressSize, &lengthSize,
                                            &extensionSize, nullptr, &typeOffset,
                                            &nextCu, &headerCuType, &err);
            if (rc == DW_DLV_ERROR || rc == DW_DLV_NO_ENTRY) {
                break;
            }
            Dwarf_Die cuDie = nullptr;
            rc = dwarf_siblingof_b(dbg, nullptr, IS_INFO, &cuDie, &err);
            if (rc != DW_DLV_OK || !cuDie) {
                continue;
            }

            CuInfo ci;
            Dwarf_Off off = 0;
            if (dwarf_dieoffset(cuDie, &off, &err) == DW_DLV_OK) {
                ci.start = off;
            }
            ci.end = nextCu;
            char* cn = nullptr;
            if (dwarf_diename(cuDie, &cn, &err) == DW_DLV_OK && cn) {
                ci.cuName = cn;
                dwarf_dealloc(dbg, cn, DW_DLA_STRING);
            }
            ci.compDir = attrString(dbg, cuDie, DW_AT_comp_dir, &err);

            char** files = nullptr;
            Dwarf_Signed fileCount = 0;
            if (dwarf_srcfiles(cuDie, &files, &fileCount, &err) == DW_DLV_OK
                && files && fileCount > 0) {
                for (Dwarf_Signed i = 0; i < fileCount; ++i) {
                    if (files[i]) {
                        ci.files.push_back(files[i]);
                    }
                }
                dwarf_dealloc(dbg, files, DW_DLA_LIST);
            }
            cus.push_back(std::move(ci));
            dwarf_dealloc(dbg, cuDie, DW_DLA_DIE);
        }
    }

    // 第二遍：按记录的各 CU 收集全局变量（所有 CU 文件表已就绪，
    // 跨 CU 的类型引用也能用其所属 CU 的表解析）
    for (const auto& cu : cus) {
        Dwarf_Die cuDie = nullptr;
        if (dwarf_offdie_b(dbg, cu.start, IS_INFO, &cuDie, &err) != DW_DLV_OK
            || !cuDie) {
            continue;
        }
        Dwarf_Die die = nullptr;
        int rc2 = dwarf_child(cuDie, &die, &err);
        while (rc2 == DW_DLV_OK && die) {
            Dwarf_Half tag = 0;
            if (dwarf_tag(die, &tag, &err) == DW_DLV_OK
                && tag == DW_TAG_variable) {
                std::string name = attrString(dbg, die, DW_AT_name, &err);
                if (!name.empty()) {
                    Dwarf_Attribute a = nullptr;
                    Dwarf_Bool external = 0;
                    if (dwarf_attr(die, DW_AT_external, &a, &err) == DW_DLV_OK
                        && a) {
                        dwarf_formflag(a, &external, &err);
                        dwarf_dealloc_attribute(a);
                    }

                    uint64_t addr = decodeGlobalAddress(dbg, die, &err);
                    if (external || addr != 0) {
                        GlobalVariableInfo v;
                        v.name       = name;
                        v.isStatic   = !external;   // 无 DW_AT_external 即文件内 static
                        v.filePath   = variableFile(&cu, dbg, die, &err);
                        {
                            Dwarf_Die td = getTypeDie(dbg, die, &err);
                            if (td) {
                                v.type = typeSignature(dbg, td, &err, 0);
                                v.typeDetail.text = describeType(dbg, td, &err, 0);
                                Dwarf_Off toff = 0;
                                if (dwarf_dieoffset(td, &toff, &err) == DW_DLV_OK) {
                                    const CuInfo* tcu = cuForOffset(cus, toff);
                                    v.typeDetail.filePath =
                                        fileFromDecl(tcu, dbg, td, &err);
                                }
                                // 大小 / 数组 / 结构体成员
                                v.size = typeByteSize(dbg, td, &err, 0);
                                // 穿透 typedef / const / volatile 得到底层类型
                                Dwarf_Die teff = resolveType(dbg, td, &err);

                                Dwarf_Half ttag = 0;
                                if (teff && dwarf_tag(teff, &ttag, &err) == DW_DLV_OK) {
                                    if (ttag == DW_TAG_array_type) {
                                        v.isArray    = true;
                                        v.arrayCount = arrayElementCount(dbg, teff, &err);
                                        // 数组元素本身是结构体/联合体时，收集元素成员，
                                        // 使每个数组元素节点可继续展开（如 tfont32[0]→成员）
                                        Dwarf_Die elemDie = getTypeDie(dbg, teff, &err);
                                        if (elemDie) {
                                            Dwarf_Die elemEff = resolveType(dbg, elemDie, &err);
                                            Dwarf_Half etag = 0;
                                            if (elemEff && dwarf_tag(elemEff, &etag, &err) == DW_DLV_OK
                                                && (etag == DW_TAG_structure_type
                                                    || etag == DW_TAG_union_type)) {
                                                collectStructMembers(dbg, elemEff, &err, v.members);
                                            }
                                            if (elemEff && elemEff != elemDie) {
                                                dwarf_dealloc(dbg, elemEff, DW_DLA_DIE);
                                            }
                                            dwarf_dealloc(dbg, elemDie, DW_DLA_DIE);
                                        }
                                    } else if (ttag == DW_TAG_structure_type
                                               || ttag == DW_TAG_union_type) {
                                    collectStructMembers(dbg, teff, &err, v.members);                                    }
                                }
                                if (teff && teff != td) {
                                    dwarf_dealloc(dbg, teff, DW_DLA_DIE);
                                }
                                dwarf_dealloc(dbg, td, DW_DLA_DIE);
                            }
                        }
                        v.address    = addr;
                        tmp.push_back(std::move(v));
                    }
                }
            }
            Dwarf_Die nextDie = nullptr;
            rc2 = dwarf_siblingof_b(dbg, die, IS_INFO, &nextDie, &err);
            dwarf_dealloc(dbg, die, DW_DLA_DIE);
            die = nextDie;
        }
        if (die) {
            dwarf_dealloc(dbg, die, DW_DLA_DIE);
        }
        dwarf_dealloc(dbg, cuDie, DW_DLA_DIE);
    }

    // 去重：同名变量优先保留有地址的（定义），跳过纯 extern 声明
    for (auto& v : tmp) {
        auto it = nameIndex.find(v.name);
        if (it == nameIndex.end()) {
            nameIndex[v.name] = out.size();
            out.push_back(std::move(v));
        } else if (v.address != 0) {
            out[it->second] = std::move(v);   // 用有地址的覆盖
        }
    }
}

} // namespace

// ---------------------------------------------------------------

DwarfApp::~DwarfApp() = default;

void DwarfApp::loadFile()
{
    m_vars.clear();
    if (m_filePath.empty()) {
        throw std::runtime_error(
            "DwarfApp: file path is empty, call setFilePath() first");
    }

    Dwarf_Debug dbg = nullptr;
    Dwarf_Error err = nullptr;
    char truePathBuf[1] = { 0 };

    int rc = dwarf_init_path(m_filePath.c_str(), truePathBuf,
                             sizeof(truePathBuf), DW_GROUPNUMBER_ANY,
                             nullptr, nullptr, &dbg, &err);
    if (rc != DW_DLV_OK) {
        std::string msg = "dwarf_init_path failed";
        if (err) {
            char* s = dwarf_errmsg(err);
            if (s) { msg += ": "; msg += s; }
            if (dbg) dwarf_dealloc_error(dbg, err);
        }
        throw std::runtime_error(msg);
    }

    try {
        m_cus.clear();
        collectGlobalVariables(m_cus,dbg, m_vars);
    } catch (...) {
        dwarf_finish(dbg);
        throw;
    }

    dwarf_finish(dbg);
}
