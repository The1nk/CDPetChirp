#include "scan.h"

#include <windows.h>
#include <cstring>

int pcs::count_name_witnesses(const std::uint8_t* code, std::size_t len, std::uint64_t code_rva, std::uint64_t table_rva,
                              std::uint64_t def_rva, std::uint32_t off)
{
    // -1: any byte (the table / default displacements and the call); -2: the name offset's 4 bytes (at 29..32)
    static const int pat[] = {0x48, 0x8B, 0x0D, -1,   -1,   -1,   -1,   0xE8, -1,   -1,   -1,   -1,   0x48, 0x8B,
                              0x0D, -1,   -1,   -1,   -1,   0x48, 0x85, 0xC0, 0x48, 0x0F, 0x45, 0xC8, 0x48, 0x8B,
                              0x89, -2,   -2,   -2,   -2,   0x48, 0x8B, 0x01, 0x33, 0xD2, 0xFF, 0x50, 0x08};
    constexpr std::size_t n = sizeof pat / sizeof *pat;
    int count = 0;
    for (std::size_t k = 0; k + n <= len; ++k) {
        if (code[k] != 0x48) continue;
        std::size_t j = 0;
        for (; j < n; ++j) {
            const int p = pat[j];
            if (p == -2 ? code[k + j] != ((off >> (8 * (j - 29))) & 0xFF) : p >= 0 && code[k + j] != p) break;
        }
        if (j != n) continue;
        std::int32_t t = 0, d = 0;
        std::memcpy(&t, code + k + 3, 4);
        std::memcpy(&d, code + k + 15, 4);
        if (code_rva + k + 7 + t != table_rva || code_rva + k + 19 + d != def_rva) return -1;
        ++count;
    }
    return count;
}

namespace {

const IMAGE_NT_HEADERS64* nt_of(std::uint64_t base)
{
    if (!base) return nullptr;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE ? nt : nullptr;
}

}

bool pcs::in_module_code(std::uint64_t module_base, std::uint64_t addr)
{
    const auto nt = nt_of(module_base);
    if (!nt || addr < module_base) return false;
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        const std::uint64_t lo = module_base + sec->VirtualAddress, hi = lo + sec->Misc.VirtualSize;
        if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) && addr >= lo && addr < hi) return true;
    }
    return false;
}

bool pcs::in_module_image(std::uint64_t module_base, std::uint64_t addr)
{
    const auto nt = nt_of(module_base);
    return nt && addr >= module_base && addr < module_base + nt->OptionalHeader.SizeOfImage;
}
