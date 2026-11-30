#include "ini_writer.h"

#include "config.h"
#include "log.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace {

struct Job {
    std::string header, name;
    std::uint16_t species;
};

std::mutex g_mu;
std::condition_variable g_cv;
std::deque<Job> g_jobs;
std::wstring g_path;
bool g_started = false;

void run()
{
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(g_mu);
            g_cv.wait(lock, [] { return !g_jobs.empty(); });
            job = std::move(g_jobs.front());
            g_jobs.pop_front();
        }
        const std::string& shown = job.name.empty() ? job.header : job.name;
        if (pcs::append_section(g_path, job.header, job.species))
            LOG("one of your pets or mounts called: %s (%04X); added [%s] to PetChirpSettings.ini", shown.c_str(),
                job.species, job.header.c_str());
        else
            LOG("one of your pets or mounts called: %s (%04X); it could not be added to PetChirpSettings.ini",
                shown.c_str(), job.species);
    }
}

}

void pcs::start_ini_writer(std::wstring ini_path)
{
    std::lock_guard<std::mutex> lock(g_mu);
    if (g_started) return;
    g_path = std::move(ini_path);
    g_started = true;
    std::thread(run).detach(); // (lives as long as the game: nothing to flush at exit, every append is closed at once)
}

void pcs::queue_ini_append(std::string header, std::string name, std::uint16_t species)
{
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_jobs.push_back({std::move(header), std::move(name), species});
    }
    g_cv.notify_one();
}
