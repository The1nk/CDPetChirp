#pragma once
// Pure checks on the game's code (no game state): testable with synthetic buffers or any loaded module.
#include <cstddef>
#include <cstdint>

namespace pcs {

// The species name offset has no runtime witness in a resolved function (the game reads names in inlined code).
// Counts, in code (its first byte at code_rva), every inlined species lookup that reads the name right after:
//   mov rcx,[rip+table]; call; mov rcx,[rip+default]; test rax,rax; cmovnz rcx,rax; mov rcx,[rcx+off];
//   mov rax,[rcx]; xor edx,edx; call [rax+8]
// Returns how many read `off` through `table` / `def_info`, or -1 if one with that offset reads another table or
// default (the shape no longer means what it did).
int count_name_witnesses(const std::uint8_t* code, std::size_t len, std::uint64_t code_rva, std::uint64_t table_rva,
                         std::uint64_t def_rva, std::uint32_t off);

bool in_module_code(std::uint64_t module_base, std::uint64_t addr);  // inside one of the module's executable sections
bool in_module_image(std::uint64_t module_base, std::uint64_t addr); // inside the module's image at all

}
