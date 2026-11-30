// probe <exe> find "<pattern>" [max]     every match in executable sections (rva)
// probe <exe> dump <rva> <len>           hex bytes
// probe <exe> calls <rva> [max]          E8/E9 rel32 call sites that target rva
// probe <exe> riprefs <rva> [max]        instructions with a disp32 (rip-relative) that resolves to rva (any length 6..10)
// probe <exe> sections
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using U8 = unsigned char;
using U64 = unsigned long long;

static U64 g_base;
static IMAGE_NT_HEADERS64* g_nt;

struct Sec { U64 va, len; bool exec; };
static std::vector<Sec> sections()
{
    std::vector<Sec> v;
    auto s = IMAGE_FIRST_SECTION(g_nt);
    for (unsigned i = 0; i < g_nt->FileHeader.NumberOfSections; ++i, ++s)
        v.push_back({s->VirtualAddress, std::min<U64>(s->Misc.VirtualSize, s->SizeOfRawData),
                     (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0});
    return v;
}

static void parse(const char* t, std::vector<int>& out)
{
    for (const char* c = t; *c;) {
        if (*c == ' ') { ++c; continue; }
        if (c[0] == '?') { out.push_back(-1); c += (c[1] == '?') ? 2 : 1; continue; }
        char h[3] = {c[0], c[1], 0};
        out.push_back(int(std::strtoul(h, nullptr, 16)));
        c += 2;
    }
}

int main(int argc, char** argv)
{
    if (argc < 3) return 2;
    HMODULE m = LoadLibraryExA(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!m) { std::printf("map failed %lu\n", GetLastError()); return 1; }
    g_base = reinterpret_cast<U64>(m) & ~3ull;
    g_nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_base + reinterpret_cast<IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    const U8* B = reinterpret_cast<const U8*>(g_base);
    std::string cmd = argv[2];
    if (cmd == "sections") {
        for (auto& s : sections()) std::printf("%llx %llx %s\n", s.va, s.len, s.exec ? "x" : "");
    } else if (cmd == "find") {
        std::vector<int> p;
        parse(argv[3], p);
        int max = argc > 4 ? atoi(argv[4]) : 40, n = 0;
        for (auto& s : sections()) {
            if (!s.exec) continue;
            for (U64 i = 0; i + p.size() <= s.len; ++i) {
                const U8* b = B + s.va + i;
                if (p[0] >= 0 && b[0] != p[0]) continue;
                size_t k = 0;
                while (k < p.size() && (p[k] < 0 || b[k] == p[k])) ++k;
                if (k == p.size() && n++ < max) std::printf("+%llx\n", s.va + i);
            }
        }
        std::printf("total %d\n", n);
    } else if (cmd == "getters") { // u16-key info getters: rva, table global, lookup callee, default global
        std::vector<int> p;
        parse("48 83 EC 28 0F B7 11 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C0 48 0F 45 C8 48 8B C1 48 83 C4 28 C3", p);
        auto rel = [&](U64 at, int end) { int d; std::memcpy(&d, B + at, 4); return at - (end - 4) + end + (long long)d - 0; };
        for (auto& s : sections()) {
            if (!s.exec) continue;
            for (U64 i = 0; i + p.size() <= s.len; ++i) {
                const U8* b = B + s.va + i;
                if (b[0] != 0x48) continue;
                size_t k = 0;
                while (k < p.size() && (p[k] < 0 || b[k] == p[k])) ++k;
                if (k != p.size()) continue;
                U64 f = s.va + i;
                int d1, d2, d3;
                std::memcpy(&d1, B + f + 10, 4); std::memcpy(&d2, B + f + 15, 4); std::memcpy(&d3, B + f + 22, 4);
                std::printf("+%llx table +%llx lookup +%llx default +%llx\n", f, f + 14 + (long long)d1, f + 19 + (long long)d2, f + 26 + (long long)d3);
                (void)rel;
            }
        }
    } else if (cmd == "inlined") { // inlined getters: "table lookup default site" per line
        std::vector<int> p;
        parse("48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C0 48 0F 45 C8", p);
        for (auto& s : sections()) {
            if (!s.exec) continue;
            for (U64 i = 0; i + p.size() <= s.len; ++i) {
                const U8* b = B + s.va + i;
                if (b[0] != 0x48 || b[1] != 0x8B || b[2] != 0x0D) continue;
                size_t k = 0;
                while (k < p.size() && (p[k] < 0 || b[k] == p[k])) ++k;
                if (k != p.size()) continue;
                U64 f = s.va + i;
                int d1, d2, d3;
                std::memcpy(&d1, B + f + 3, 4); std::memcpy(&d2, B + f + 8, 4); std::memcpy(&d3, B + f + 15, 4);
                std::printf("%llx %llx %llx +%llx", f + 7 + (long long)d1, f + 12 + (long long)d2, f + 19 + (long long)d3, f);
                // the text vcall right after: mov rcx,[rcx+disp]; mov rax,[rcx]; xor edx,edx; call [rax+8]
                const U8* a = B + f + 26;
                if (a[0] == 0x48 && a[1] == 0x8B && a[2] == 0x49 && a[3] == 0x48 - 0x48 + a[3] && a[4] == 0x48 && a[5] == 0x8B && a[6] == 0x01 && a[7] == 0x33)
                    std::printf(" text+%x", a[3]);
                else if (a[0] == 0x48 && a[1] == 0x8B && a[2] == 0x89 && a[7] == 0x48 && a[8] == 0x8B && a[9] == 0x01 && a[10] == 0x33)
                    std::printf(" text+%x", *reinterpret_cast<const unsigned*>(a + 3));
                std::printf("\n");
            }
        }
    } else if (cmd == "vtable") { // vtable <rtti name> [slots]: primary vtable rva and its first slots
        const char* name = argv[3];
        int nslots = argc > 4 ? atoi(argv[4]) : 8;
        size_t len = std::strlen(name) + 1;
        U64 imagebase = g_nt->OptionalHeader.ImageBase;
        for (auto& s : sections()) {
            if (s.exec) continue;
            for (U64 i = 0; i + len <= s.len; ++i) {
                if (std::memcmp(B + s.va + i, name, len) != 0) continue;
                unsigned td = unsigned(s.va + i - 0x10);
                for (auto& s2 : sections()) {
                    if (s2.exec) continue;
                    for (U64 j = 12; j + 4 <= s2.len; j += 4) {
                        unsigned v; std::memcpy(&v, B + s2.va + j, 4);
                        if (v != td) continue;
                        const unsigned* col = reinterpret_cast<const unsigned*>(B + s2.va + j - 12);
                        if (col[0] != 1 || col[1] != 0 || col[5] != unsigned(s2.va + j - 12)) continue;
                        U64 colva = imagebase + s2.va + j - 12;
                        for (auto& s3 : sections()) {
                            if (s3.exec) continue;
                            for (U64 k = 0; k + 8 <= s3.len; k += 8) {
                                U64 p; std::memcpy(&p, B + s3.va + k, 8);
                                if (p != colva) continue;
                                U64 vt = s3.va + k + 8;
                                std::printf("%s vtable +%llx:", name, vt);
                                for (int q = 0; q < nslots; ++q) {
                                    U64 f; std::memcpy(&f, B + vt + q * 8, 8);
                                    std::printf(" [%d]+%llx", q, f - imagebase);
                                }
                                std::printf("\n");
                                return 0;
                            }
                        }
                    }
                }
            }
        }
        std::printf("%s: not found\n", name);
    } else if (cmd == "dump") {
        U64 rva = strtoull(argv[3], nullptr, 16), len = strtoull(argv[4], nullptr, 0);
        for (U64 i = 0; i < len; i += 16) {
            std::printf("+%llx:", rva + i);
            for (U64 j = i; j < i + 16 && j < len; ++j) std::printf(" %02X", B[rva + j]);
            std::printf("\n");
        }
    } else if (cmd == "calls" || cmd == "riprefs") {
        U64 target = strtoull(argv[3], nullptr, 16);
        int max = argc > 4 ? atoi(argv[4]) : 40, n = 0;
        bool calls = cmd == "calls";
        for (auto& s : sections()) {
            if (!s.exec) continue;
            for (U64 i = 0; i + 5 <= s.len; ++i) {
                U64 at = s.va + i;
                int disp;
                if (calls) {
                    U8 op = B[at];
                    if (op != 0xE8 && op != 0xE9) continue;
                    std::memcpy(&disp, B + at + 1, 4);
                    if (at + 5 + (long long)disp == target && n++ < max) std::printf("+%llx %s\n", at, op == 0xE8 ? "call" : "jmp");
                } else {
                    std::memcpy(&disp, B + at, 4);
                    for (int end = 4; end <= 5; ++end) // disp32 then 0 or 1 imm byte
                        if (at + end + (long long)disp == target && n++ < max) std::printf("disp at +%llx (imm %d)\n", at, end - 4);
                }
            }
        }
        std::printf("total %d\n", n);
    }
    return 0;
}
