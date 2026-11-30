#include "test.h"

#include "scan.h"

#include <windows.h>
#include <cstring>
#include <vector>

// One inlined species lookup followed by a name read, at code rva `at`, reading `table` / `def` and name offset `off`.
static void put_witness(std::vector<unsigned char>& code, size_t at, std::uint64_t code_rva, std::uint64_t table,
                        std::uint64_t def, std::uint32_t off)
{
    const unsigned char w[] = {0x48, 0x8B, 0x0D, 0, 0, 0, 0, 0xE8, 1, 2, 3, 4, 0x48, 0x8B, 0x0D, 0, 0, 0, 0, 0x48, 0x85, 0xC0,
                               0x48, 0x0F, 0x45, 0xC8, 0x48, 0x8B, 0x89, 0, 0, 0, 0, 0x48, 0x8B, 0x01, 0x33, 0xD2, 0xFF, 0x50, 0x08};
    std::memcpy(code.data() + at, w, sizeof w);
    std::int32_t t = static_cast<std::int32_t>(table - (code_rva + at + 7));
    std::int32_t d = static_cast<std::int32_t>(def - (code_rva + at + 19));
    std::memcpy(code.data() + at + 3, &t, 4);
    std::memcpy(code.data() + at + 15, &d, 4);
    std::memcpy(code.data() + at + 29, &off, 4);
}

TEST(test_name_witnesses_counted_and_checked)
{
    const std::uint64_t rva = 0x1000, table = 0x73f2178, def = 0x736cf90;
    std::vector<unsigned char> code(0x400, 0xCC);
    put_witness(code, 0x10, rva, table, def, 0x110);
    put_witness(code, 0x100, rva, table, def, 0x110);
    put_witness(code, 0x200, rva, table, def, 0x118); // another field: not a witness for +0x110
    CHECK(pcs::count_name_witnesses(code.data(), code.size(), rva, table, def, 0x110) == 2);
    put_witness(code, 0x300, rva, table + 8, def, 0x110); // the same shape on another table: the pattern means something else now
    CHECK(pcs::count_name_witnesses(code.data(), code.size(), rva, table, def, 0x110) == -1);
    put_witness(code, 0x300, rva, table, def + 8, 0x110); // ... or another default
    CHECK(pcs::count_name_witnesses(code.data(), code.size(), rva, table, def, 0x110) == -1);
}

static int g_some_data = 42;
static int some_function() { return g_some_data; }

TEST(test_in_module_code)
{
    const auto base = reinterpret_cast<std::uint64_t>(GetModuleHandleW(nullptr));
    CHECK(pcs::in_module_code(base, reinterpret_cast<std::uint64_t>(&some_function)));
    CHECK(!pcs::in_module_code(base, reinterpret_cast<std::uint64_t>(&g_some_data)));
    CHECK(!pcs::in_module_code(base, 0));
    CHECK(pcs::in_module_image(base, reinterpret_cast<std::uint64_t>(&g_some_data)));
    CHECK(!pcs::in_module_image(base, 0x10000));
}
