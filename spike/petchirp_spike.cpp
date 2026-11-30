// THROWAWAY SPIKE: logs the animation sound frame events (VoiceSound / SoundEvent) with the actor that
// fired them, so we can see whether a pet's calls come through them. Only for CrimsonDesert 2.06.00 (exe 6B07E5E9).
// Log: PetChirpSpike.log beside the .asi. F9 writes a MARK line (press it when you hear a screech).
// v2: every fire of both events, with the per-call structures (a2, a3) copied before the original runs.
// v3: ownership: each caller's owner chain against the playable characters' (HERO lines); reads checked first.
// v4: actor class names (CLASS), the player's data searched for the pets (PETLINK), raw dumps in PetChirpSpike.dump.txt.
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <tuple>

using U64 = std::uint64_t;
using U32 = std::uint32_t;
using U16 = std::uint16_t;
using U8 = std::uint8_t;

namespace {

constexpr U32 kStamp = 0x6B07E5E9;
struct Target {
    const char* name;
    U64 rva;
    const char* first; // its first bytes (checked before hooking)
};
const Target kTargets[] = {
    {"VoiceSound", 0x800a10, "48 8B C4 48 89 58 08 48 89 70 18 48 89 78 20 48 89 50 10 55 41 54 41 55 41 56 41 57"},
    {"SoundEvent", 0x7fc3a0, "40 53 48 83 EC 30 48 8B 44 24 60 48 8B DA 0F B6 50 08 4C 8B 10"},
    // (KillSound's fire function, +801050, is a jmp into the protected code: not hooked)
};
constexpr int kTargetCount = 2;

U64 g_base = 0;
FILE* g_log = nullptr;
std::mutex g_mu;

void logf(const char* fmt, ...)
{
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_log, "[%02u:%02u:%02u.%03u] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a;
    va_start(a, fmt);
    std::vfprintf(g_log, fmt, a);
    va_end(a);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

// --- Guarded reads: the range is checked against the memory map first (cached per thread), so a bad pointer is
// refused instead of faulting (v3: other plugins' crash handlers logged the faults); SEH only as a last resort.
thread_local U64 t_ok_lo = 0, t_ok_hi = 0; // last readable region seen

bool readable(U64 p, size_t n)
{
    if (p >= t_ok_lo && p + n <= t_ok_hi) return true;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
    const DWORD bad = PAGE_NOACCESS | PAGE_GUARD;
    const DWORD ok = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                     PAGE_EXECUTE_WRITECOPY;
    if ((mi.Protect & bad) || !(mi.Protect & ok)) return false;
    U64 lo = reinterpret_cast<U64>(mi.BaseAddress), hi = lo + mi.RegionSize;
    if (p + n > hi) return false;
    t_ok_lo = lo, t_ok_hi = hi;
    return true;
}

bool rd_raw(U64 p, void* out, size_t n)
{
    if (p < 0x10000 || p > 0x00007FFFFFFEFFFFull || !readable(p, n)) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
U64 rp(U64 p)
{
    U64 v = 0;
    return rd_raw(p, &v, 8) ? v : 0;
}
// A printable ASCII string of at least 4 chars at p (copied into out), or false.
bool ascii_at(U64 p, char* out, size_t cap)
{
    char buf[96] = {};
    if (!rd_raw(p, buf, sizeof buf - 1)) {
        // (near the end of a page: try shorter)
        if (!rd_raw(p, buf, 16)) return false;
        buf[16] = 0;
    }
    size_t n = 0;
    while (n < sizeof buf - 1 && buf[n] >= 0x20 && buf[n] < 0x7f) ++n;
    if (n < 4 || (buf[n] != 0 && n < sizeof buf - 1)) return false;
    buf[n] = 0;
    strncpy_s(out, cap, buf, _TRUNCATE);
    return true;
}

// "+off: str" for every qword in [obj, obj+len) that points to a string, or to a pointer to a string.
std::string strings_in(U64 obj, U32 len)
{
    std::string s;
    char str[96], one[160];
    for (U32 o = 0; o < len; o += 8) {
        U64 p = rp(obj + o);
        if (!p) continue;
        if (ascii_at(p, str, sizeof str)) {
            std::snprintf(one, sizeof one, " +%X:\"%s\"", o, str);
            s += one;
        } else if (U64 q = rp(p); q && ascii_at(q, str, sizeof str)) {
            std::snprintf(one, sizeof one, " +%X->\"%s\"", o, str);
            s += one;
        }
    }
    return s;
}

std::string hex_of(U64 obj, U32 len)
{
    std::string s;
    U8 b[0x100];
    if (len > sizeof b || !rd_raw(obj, b, len)) return "(unreadable)";
    char one[4];
    for (U32 i = 0; i < len; ++i) {
        std::snprintf(one, sizeof one, i % 8 ? "%02X" : " %02X", b[i]);
        s += one;
    }
    return s;
}

// The fire functions reach the actor through their 5th argument: actor = *a5 (as VoiceSound does: r12 = [a5]).
U16 species_of(U64 actor, U64* record)
{
    U64 comp = rp(actor + 0x68);
    U64 rec = comp ? rp(comp + 0x20) : 0;
    if (record) *record = rec;
    U16 k = 0xFFFF;
    if (rec) rd_raw(rec + 0x30, &k, 2);
    return k;
}

// --- Aggregation ---
struct Stat {
    U64 count = 0, first = 0, last = 0, reported = 0;
};
std::map<std::tuple<int, U64, U64>, Stat> g_stats; // (target, actor, event object) -> stat
std::atomic<U64> g_fires[kTargetCount];

using FireFn = U64(__fastcall*)(U64, U64, U64, U64, U64, U64, U64, U64, U64, U64);
FireFn g_orig[kTargetCount] = {};

// The per-call arguments (a2, a3: the caller's stack structures), copied before the original runs.
struct Snap {
    U8 a2[0x80], a3[0x80];
    bool ok2, ok3;
};

std::string hex_buf(const U8* b, U32 len)
{
    std::string s;
    char one[4];
    for (U32 i = 0; i < len; ++i) {
        std::snprintf(one, sizeof one, i % 8 ? "%02X" : " %02X", b[i]);
        s += one;
    }
    return s;
}

// Strings reachable from the qwords of a copied buffer (one or two pointers deep).
std::string strings_buf(const U8* b, U32 len)
{
    std::string s;
    char str[96], one[160];
    for (U32 o = 0; o + 8 <= len; o += 8) {
        U64 p;
        std::memcpy(&p, b + o, 8);
        if (!p) continue;
        if (ascii_at(p, str, sizeof str)) {
            std::snprintf(one, sizeof one, " +%X:\"%s\"", o, str);
            s += one;
        } else if (U64 q = rp(p); q && ascii_at(q, str, sizeof str)) {
            std::snprintf(one, sizeof one, " +%X->\"%s\"", o, str);
            s += one;
        }
    }
    return s;
}

// --- v3: who owns a calling creature? ---
// The playable characters (species 0000 Kliff, 0003 Damiane, 0005 Oongka, as Gear Hide Wheel reads them) show up in
// the sound events too: remember their actor, component (actor+0x68) and context (component+0x120, the chain
// EnhancedPets matches the game's owner check against). For each other caller: its own context, whether it equals a
// protagonist's, and every offset in its actor / component / context that holds a protagonist's actor, component or
// context (an owner link, wherever it is).
struct Who {
    U64 actor, comp, ctx;
    U16 sp;
};
Who g_hero[8];
int g_heroes = 0;

bool is_hero_species(U16 sp) { return sp == 0 || sp == 3 || sp == 5; }

void learn_hero(U64 actor, U16 sp)
{
    std::lock_guard<std::mutex> lock(g_mu);
    for (int i = 0; i < g_heroes; ++i)
        if (g_hero[i].actor == actor) return;
    if (g_heroes == 8) return;
    U64 comp = rp(actor + 0x68);
    g_hero[g_heroes++] = {actor, comp, comp ? rp(comp + 0x120) : 0, sp};
    if (g_log) {
        std::fprintf(g_log, "HERO species %04X actor %llX comp %llX ctx %llX\n", sp, actor, comp,
                     g_hero[g_heroes - 1].ctx);
        std::fflush(g_log);
    }
}

// " actor+0x1A0=hero0000.actor ..." for every qword in [base, base+len) equal to a protagonist's actor / comp / ctx.
std::string links_in(const char* what, U64 base, U32 len)
{
    std::string s;
    if (!base) return s;
    U64 buf[0x800 / 8];
    if (len > sizeof buf || !rd_raw(base, buf, len)) return s;
    Who h[8];
    int n;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        n = g_heroes;
        std::memcpy(h, g_hero, sizeof h);
    }
    char one[96];
    for (U32 i = 0; i < len / 8; ++i) {
        if (!buf[i]) continue;
        for (int k = 0; k < n; ++k) {
            const char* f = buf[i] == h[k].actor ? "actor" : buf[i] == h[k].comp ? "comp" : buf[i] == h[k].ctx ? "ctx" : nullptr;
            if (!f) continue;
            std::snprintf(one, sizeof one, " %s+0x%X=hero%04X.%s", what, i * 8, h[k].sp, f);
            s += one;
        }
    }
    return s;
}

std::string ownership(U64 actor, U64* ctx_out)
{
    U64 comp = rp(actor + 0x68);
    U64 ctx = comp ? rp(comp + 0x120) : 0;
    if (ctx_out) *ctx_out = ctx;
    bool same = false;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        for (int k = 0; k < g_heroes; ++k) same = same || (ctx && ctx == g_hero[k].ctx);
    }
    char head[96];
    std::snprintf(head, sizeof head, "ctx %llX%s |", ctx, same ? " (= a hero's ctx)" : "");
    std::string links = links_in("actor", actor, 0x800) + links_in("comp", comp, 0x800) + links_in("ctx", ctx, 0x400);
    return head + (links.empty() ? std::string(" no links") : links);
}

// --- v4: what kind of actor, does the player point at the pet, raw dumps for offline comparison ---
FILE* g_dump = nullptr; // PetChirpSpike.dump.txt

// MSVC RTTI class name of a polymorphic object ("?" if not one).
std::string class_of(U64 obj)
{
    U64 vt = rp(obj), col = vt ? rp(vt - 8) : 0;
    U32 sig = 0, td = 0;
    char name[96];
    if (!col || !rd_raw(col, &sig, 4) || sig != 1 || !rd_raw(col + 0xC, &td, 4)) return "?";
    if (!ascii_at(g_base + td + 0x10, name, sizeof name)) return "?";
    return name;
}

void dump(const char* label, U64 base, U32 len)
{
    U8 b[0x800];
    if (!g_dump || !base || len > sizeof b || !rd_raw(base, b, len)) return;
    std::lock_guard<std::mutex> lock(g_mu);
    std::fprintf(g_dump, "== %s @ %llX (%s)\n", label, base, class_of(base).c_str());
    for (U32 i = 0; i < len; i += 32) {
        std::fprintf(g_dump, "%04X:", i);
        for (U32 j = i; j < i + 32; j += 8) {
            U64 q;
            std::memcpy(&q, b + j, 8);
            std::fprintf(g_dump, " %016llX", q);
        }
        std::fputc('\n', g_dump);
    }
    std::fflush(g_dump);
}

// Paths from the player's actor / component to the pet's actor or component: one level ("hero.comp+0xA0") or two
// ("hero.comp+0xA0->+0x18"), the pointer at the first level followed into its first 0x400 bytes.
std::string reverse_links(U64 pet_actor, U64 pet_comp)
{
    Who h[8];
    int n;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        n = g_heroes;
        std::memcpy(h, g_hero, sizeof h);
    }
    std::string s;
    char one[128];
    auto is_pet = [&](U64 v) { return v && (v == pet_actor || v == pet_comp); };
    for (int k = 0; k < n; ++k) {
        const U64 roots[2] = {h[k].actor, h[k].comp};
        for (int r = 0; r < 2; ++r) {
            U64 lvl1[0x800 / 8];
            if (!roots[r] || !rd_raw(roots[r], lvl1, sizeof lvl1)) continue;
            for (U32 i = 0; i < 0x100; ++i) {
                if (is_pet(lvl1[i])) {
                    std::snprintf(one, sizeof one, " hero%04X.%s+0x%X=pet.%s", h[k].sp, r ? "comp" : "actor", i * 8,
                                  lvl1[i] == pet_actor ? "actor" : "comp");
                    s += one;
                    continue;
                }
                U64 lvl2[0x400 / 8];
                if (lvl1[i] < 0x10000 || !rd_raw(lvl1[i], lvl2, sizeof lvl2)) continue;
                for (U32 j = 0; j < 0x80; ++j)
                    if (is_pet(lvl2[j])) {
                        std::snprintf(one, sizeof one, " hero%04X.%s+0x%X->+0x%X=pet.%s", h[k].sp, r ? "comp" : "actor",
                                      i * 8, j * 8, lvl2[j] == pet_actor ? "actor" : "comp");
                        s += one;
                    }
            }
        }
    }
    return s.empty() ? std::string(" none") : s;
}

bool is_pet_species(U16 sp) { return sp == 0x1A17 || sp == 0x19E0; } // (spike: the wyvern and the cat, from v2 / v3)

std::map<U64, U64> g_pet_checked;  // pet actor -> last reverse-link check (every 20 s while it calls)
std::map<U16, int> g_dumped_species; // dumps: every pet actor; the first actor of up to 8 other calling species

void study(int t, U64 actor, U16 sp, bool first_seen)
{
    U64 comp = rp(actor + 0x68);
    if (first_seen && t == 0)
        logf("CLASS species %04X actor %llX: actor %s, comp %s, record %s", sp, actor, class_of(actor).c_str(),
             class_of(comp).c_str(), class_of(rp(comp + 0x20)).c_str());
    bool want_dump = false;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (first_seen && t == 0) {
            if (is_pet_species(sp)) want_dump = true;
            else if (!g_dumped_species.count(sp) && g_dumped_species.size() < 16) want_dump = (g_dumped_species[sp] = 1);
        }
    }
    if (want_dump) {
        char label[64];
        std::snprintf(label, sizeof label, "species %04X actor", sp);
        dump(label, actor, 0x800);
        std::snprintf(label, sizeof label, "species %04X comp", sp);
        dump(label, comp, 0x800);
        std::snprintf(label, sizeof label, "species %04X record", sp);
        dump(label, rp(comp + 0x20), 0x200);
    }
    if (!is_pet_species(sp)) return;
    U64 now = GetTickCount64();
    {
        std::lock_guard<std::mutex> lock(g_mu);
        U64& last = g_pet_checked[actor];
        if (last && now - last < 20000) return;
        last = now;
    }
    logf("PETLINK species %04X actor %llX comp %llX: player ->%s", sp, actor, comp, reverse_links(actor, comp).c_str());
}

void note(int t, U64 evt, U64 a2, U64 a3, U64 a4, U64 a5, const Snap& sn)
{
    (void)evt, (void)a2, (void)a3, (void)a4, (void)sn;
    g_fires[t].fetch_add(1);
    U64 actor = rp(a5);
    if (!actor) return;
    U64 now = GetTickCount64();
    bool first_seen = false;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        Stat& s = g_stats[{t, actor, 0}];
        first_seen = s.count == 0;
        if (first_seen) s.first = now;
        ++s.count;
        s.last = now;
    }
    U16 sp = species_of(actor, nullptr);
    if (is_hero_species(sp)) {
        if (first_seen) { // (v4: the player's data, for the offline id comparison)
            learn_hero(actor, sp);
            char label[64];
            std::snprintf(label, sizeof label, "HERO %04X actor", sp);
            dump(label, actor, 0x800);
            std::snprintf(label, sizeof label, "HERO %04X comp", sp);
            dump(label, rp(actor + 0x68), 0x800);
        }
        return;
    }
    study(t, actor, sp, first_seen);
    // VoiceSound: every fire (the calls); SoundEvent: first sight only (it is too frequent to log every fire).
    if (t == 0 || first_seen)
        logf("%s %s actor %llX species %04X %s", first_seen ? "NEW " : "fire", kTargets[t].name, actor, sp,
             ownership(actor, nullptr).c_str());
}

// Pass-through hooks: only integer moves before the original runs (its float arguments, if any, stay in xmm1-3).
template <int T>
U64 __fastcall fire_hook(U64 a1, U64 a2, U64 a3, U64 a4, U64 a5, U64 a6, U64 a7, U64 a8, U64 a9, U64 a10)
{
    // (every argument is a pointer: copying before the call cannot disturb float arguments in xmm1-3)
    Snap sn;
    sn.ok2 = rd_raw(a2, sn.a2, sizeof sn.a2);
    sn.ok3 = rd_raw(a3, sn.a3, sizeof sn.a3);
    U64 r = g_orig[T](a1, a2, a3, a4, a5, a6, a7, a8, a9, a10);
    note(T, a1, a2, a3, a4, a5, sn);
    return r;
}
void* const kHooks[kTargetCount] = {reinterpret_cast<void*>(&fire_hook<0>), reinterpret_cast<void*>(&fire_hook<1>)};

bool matches(U64 a, const char* pattern)
{
    for (const char* c = pattern; *c;) {
        if (*c == ' ') { ++c; continue; }
        char h[3] = {c[0], c[1], 0};
        U8 b = 0;
        if (!rd_raw(a, &b, 1) || b != U8(std::strtoul(h, nullptr, 16))) return false;
        ++a, c += 2;
    }
    return true;
}

// Every 15 s: actors whose events fired since the last summary, with counts and the mean gap.
void summary()
{
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_log) return;
    std::fprintf(g_log, "---- summary (fires: VoiceSound %llu, SoundEvent %llu)\n", g_fires[0].load(), g_fires[1].load());
    for (auto& [k, s] : g_stats) {
        if (s.count == s.reported) continue;
        auto [t, actor, evt] = k;
        double gap = s.count > 1 ? double(s.last - s.first) / double(s.count - 1) / 1000.0 : 0.0;
        std::fprintf(g_log, "     %-10s actor %llX evt %llX: %llu fires, mean gap %.1f s\n", kTargets[t].name, actor,
                     evt, s.count, gap);
        s.reported = s.count;
    }
    std::fflush(g_log);
}

DWORD WINAPI worker(LPVOID)
{
    bool f9 = false;
    U64 next = GetTickCount64() + 15000;
    int marks = 0;
    for (;;) {
        bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
        if (down && !f9) logf("MARK %d ==================== (F9)", ++marks);
        f9 = down;
        if (GetTickCount64() >= next) {
            summary();
            next += 15000;
        }
        Sleep(20);
    }
}

DWORD WINAPI init(LPVOID self)
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(static_cast<HMODULE>(self), path, MAX_PATH);
    std::wstring p = path;
    p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"PetChirpSpike.log";
    _wfopen_s(&g_log, p.c_str(), L"w");
    std::wstring d = p.substr(0, p.size() - 4) + L".dump.txt"; // (v4: raw actor / component dumps)
    _wfopen_s(&g_dump, d.c_str(), L"w");
    g_base = reinterpret_cast<U64>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    logf("Pet chirp spike v4 started (exe %08X)", nt->FileHeader.TimeDateStamp);
    if (nt->FileHeader.TimeDateStamp != kStamp) {
        logf("not the 2.06.00 exe (%08X); doing nothing", kStamp);
        return 0;
    }
    if (MH_STATUS s = MH_Initialize(); s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED) {
        logf("MinHook failed; doing nothing");
        return 0;
    }
    for (int i = 0; i < kTargetCount; ++i) {
        U64 a = g_base + kTargets[i].rva;
        if (kTargets[i].first && !matches(a, kTargets[i].first)) {
            logf("%s: unexpected bytes at +%llX; not hooked", kTargets[i].name, kTargets[i].rva);
            continue;
        }
        void* t = reinterpret_cast<void*>(a);
        bool ok = MH_CreateHook(t, kHooks[i], reinterpret_cast<void**>(&g_orig[i])) == MH_OK && MH_EnableHook(t) == MH_OK;
        logf("%s (+%llX): %s", kTargets[i].name, kTargets[i].rva, ok ? "hooked" : "hook FAILED");
    }
    if (HANDLE h = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr)) CloseHandle(h);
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
