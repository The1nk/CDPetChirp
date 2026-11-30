// Pet Chirp Settings: how often each of the player's pets may call (Crimson Desert ASI plugin).
#include "addrs.h"
#include "config.h"
#include "game.h"
#include "ini_writer.h"
#include "log.h"
#include "names.h"
#include "voice.h"

#include <windows.h>
#include <memory>
#include <string>

namespace {

constexpr const char* kVersion = "0.2.0";
HMODULE g_self = nullptr;
std::unique_ptr<pcs::Throttle> g_throttle; // (the hook uses it until the DLL unloads: the game is gone by then)

std::string code_of(std::uint16_t species)
{
    char buf[8];
    std::snprintf(buf, sizeof buf, "%04X", species);
    return buf;
}

bool in_game_process()
{
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring exe = buf;
    exe = exe.substr(exe.find_last_of(L"/\\") + 1);
    return _wcsicmp(exe.c_str(), L"CrimsonDesert.exe") == 0;
}

DWORD WINAPI init_thread(LPVOID)
{
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(g_self, buf, MAX_PATH);
    std::wstring path = buf;
    const std::wstring dir = path.substr(0, path.find_last_of(L"/\\") + 1);
    logx::open((dir + L"PetChirpSettings.log").c_str());
    LOG("Pet Chirp Settings %s started", kVersion);

    std::vector<std::string> notes;
    pcs::Settings settings = pcs::load_or_write_settings(dir + L"PetChirpSettings.ini", &notes);
    for (const auto& n : notes) LOG("settings: %s", n.c_str());
    for (const auto& r : settings.pets)
        LOG("settings: %s: %s%s", r.name.empty() ? ("species " + code_of(r.species)).c_str() : r.name.c_str(),
            r.off ? "off" : r.min_ms ? (std::to_string(r.min_ms / 1000) + " s between calls").c_str() : "as the game does",
            r.at_camp ? ", also at camp" : "");
    const std::size_t pets = settings.pets.size();
    g_throttle = std::make_unique<pcs::Throttle>(std::move(settings), &pcs::species_name);

    pcs::g_base = game::main_module().base;
    const bool all = pcs::resolve_addresses(dir + L"PetChirpSettings.cache", false);
    if (pcs::g_names_ok)
        LOG("names: on (%d places in the game's code confirm where names are read)", pcs::g_name_witnesses);
    else
        LOG("names: not available (%d confirmations); name sections are ignored, code sections still work",
            pcs::g_name_witnesses);
    pcs::start_ini_writer(dir + L"PetChirpSettings.ini");
    bool on = false;
    if (!pcs::calls_allowed(all, pcs::g_offsets_confirmed, 2))
        LOG("calls: %s; pets call as the game does", all ? "the game's code no longer confirms where the species is read (game update?)"
                                                          : "a game address was not found (unsupported game version?)");
    else
        on = pcs::install_voice(g_throttle.get());
    LOG("ready: %zu pet(s) configured, calls %s", pets, on ? "on" : "OFF");
    return 0;
}

}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        if (!in_game_process()) return TRUE;
        g_self = inst;
        if (HANDLE t = CreateThread(nullptr, 0, init_thread, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
