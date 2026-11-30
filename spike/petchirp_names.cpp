// THROWAWAY SPIKE v5: names for species codes. On the first VoiceSound call (the world is loaded by then, and we are
// on a game thread), walks the species table and logs every code with its display name and any internal name strings.
// Only for CrimsonDesert 2.06.00 (exe 6B07E5E9). Log: PetChirpNames.log beside the .asi.
//   species code -> info: the standalone getter +3E5590 (const u16* key), table global +73F2178, default +736CF90
//   info + 0x110 -> text object; its vfunc 1 (text, 0) -> UTF-8 string (46 game call sites read it this way)
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

using U64 = std::uint64_t;
using U32 = std::uint32_t;
using U16 = std::uint16_t;
using U8 = std::uint8_t;

namespace {

constexpr U32 kStamp = 0x6B07E5E9;
constexpr U64 kRvaFire = 0x800a10, kRvaGetter = 0x3e5590, kRvaTable = 0x73f2178, kRvaDefault = 0x736cf90;
constexpr U32 kOffName = 0x110;
const char* kFireStart = "48 8B C4 48 89 58 08 48 89 70 18 48 89 78 20 48 89 50 10 55 41 54 41 55 41 56 41 57";
const char* kGetterBytes = "48 83 EC 28 0F B7 11 48 8B 0D"; // sub rsp,28; movzx edx,word[rcx]; mov rcx,[rip+table]

U64 g_base = 0;
FILE* g_log = nullptr;
std::atomic<bool> g_done{false};

void logf(const char* fmt, ...)
{
    if (!g_log) return;
    va_list a;
    va_start(a, fmt);
    std::vfprintf(g_log, fmt, a);
    va_end(a);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

bool readable(U64 p, size_t n)
{
    if (p < 0x10000 || p > 0x00007FFFFFFEFFFFull) return false;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
    if ((mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !(mi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) return false;
    return p + n <= reinterpret_cast<U64>(mi.BaseAddress) + mi.RegionSize;
}
bool rd(U64 p, void* out, size_t n)
{
    if (!readable(p, n)) return false;
    std::memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}
U64 rp(U64 p)
{
    U64 v = 0;
    return rd(p, &v, 8) ? v : 0;
}
bool matches(U64 a, const char* pattern)
{
    for (const char* c = pattern; *c;) {
        if (*c == ' ') { ++c; continue; }
        char h[3] = {c[0], c[1], 0};
        U8 b = 0;
        if (!rd(a, &b, 1) || b != U8(std::strtoul(h, nullptr, 16))) return false;
        ++a, c += 2;
    }
    return true;
}
// A printable string of at least 3 chars at p (UTF-8 allowed: bytes >= 0x20 except 0x7F), else empty.
std::string str_at(U64 p)
{
    char buf[128] = {};
    if (!rd(p, buf, 64) && !rd(p, buf, 16)) return {};
    size_t n = 0;
    while (n < sizeof buf - 1 && static_cast<U8>(buf[n]) >= 0x20 && buf[n] != 0x7f) ++n;
    if (n < 3 || buf[n] != 0) return {};
    return std::string(buf, n);
}

using GetterFn = U64(__fastcall*)(const U16*);
using TextFn = const char*(__fastcall*)(U64, U64);

// The text object's string, through its vfunc 1 (as the game does). SEH: a spike may call into the game blind.
const char* text_of(U64 text)
{
    U64 vt = rp(text), fn = vt ? rp(vt + 8) : 0;
    if (!fn) return nullptr;
    __try {
        return reinterpret_cast<TextFn>(fn)(text, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
U64 info_of(U16 key)
{
    __try {
        return reinterpret_cast<GetterFn>(g_base + kRvaGetter)(&key);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void dump_names()
{
    U64 table = rp(g_base + kRvaTable), def = rp(g_base + kRvaDefault);
    U32 count = 0;
    rd(table + 0x20, &count, 4);
    logf("species table %llX, %u entries, default info %llX", table, count, def);
    if (count > 0x10000) count = 0x10000;
    int named = 0;
    for (U32 k = 0; k < count; ++k) {
        U64 info = info_of(static_cast<U16>(k));
        if (!info || info == def) continue;
        const char* shown = text_of(rp(info + kOffName));
        std::string name = shown ? str_at(reinterpret_cast<U64>(shown)) : std::string();
        // internal names: strings reachable from the record's first 0x120 bytes (one or two pointers deep)
        std::string internal;
        for (U32 o = 0; o < 0x120 && internal.size() < 160; o += 8) {
            U64 p = rp(info + o);
            std::string s = p ? str_at(p) : std::string();
            if (s.empty() && p) s = str_at(rp(p));
            if (!s.empty()) {
                char one[16];
                std::snprintf(one, sizeof one, " +%X:", o);
                internal += one + s;
            }
        }
        named += !name.empty();
        logf("%04X | %s |%s", k, name.empty() ? "(no name)" : name.c_str(), internal.c_str());
    }
    logf("done: %d named", named);
}

using FireFn = U64(__fastcall*)(U64, U64, U64, U64, U64, U64, U64, U64, U64, U64);
FireFn g_orig = nullptr;

U64 __fastcall fire_hook(U64 a1, U64 a2, U64 a3, U64 a4, U64 a5, U64 a6, U64 a7, U64 a8, U64 a9, U64 a10)
{
    U64 r = g_orig(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
    if (!g_done.exchange(true)) dump_names(); // (once, on this game thread, after the original ran)
    return r;
}

DWORD WINAPI init(LPVOID self)
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(static_cast<HMODULE>(self), path, MAX_PATH);
    std::wstring p = path;
    p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"PetChirpNames.log";
    _wfopen_s(&g_log, p.c_str(), L"w");
    g_base = reinterpret_cast<U64>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    logf("Pet chirp names spike v5 started (exe %08X)", nt->FileHeader.TimeDateStamp);
    if (nt->FileHeader.TimeDateStamp != kStamp) return logf("not the 2.06.00 exe; doing nothing"), 0;
    if (!matches(g_base + kRvaGetter, kGetterBytes)) return logf("the species getter is not at +%llX; doing nothing", kRvaGetter), 0;
    // (Pet Chirp Settings may already hook the fire function: then its first bytes are a jmp; MinHook chains either way)
    if (!matches(g_base + kRvaFire, kFireStart) && !matches(g_base + kRvaFire, "E9")) return logf("unexpected bytes at the fire function; doing nothing"), 0;
    if (MH_STATUS s = MH_Initialize(); s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED) return logf("MinHook failed"), 0;
    void* t = reinterpret_cast<void*>(g_base + kRvaFire);
    bool ok = MH_CreateHook(t, reinterpret_cast<void*>(&fire_hook), reinterpret_cast<void**>(&g_orig)) == MH_OK && MH_EnableHook(t) == MH_OK;
    logf("fire function hooked: %s; the names are written at the first creature call", ok ? "yes" : "NO");
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (!wcsstr(exe, L"CrimsonDesert.exe")) return TRUE;
        if (HANDLE h = CreateThread(nullptr, 0, init, inst, 0, nullptr)) CloseHandle(h);
    }
    return TRUE;
}
