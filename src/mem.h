#pragma once
// Reads of the game's memory, checked against the memory map first: a bad pointer is refused, never faulted on
// (other plugins' crash handlers log first-chance faults).
#include <cstddef>
#include <cstdint>

namespace pcs {

bool readable(std::uint64_t p, std::size_t n); // committed, readable, not a guard page, all in one region
bool writable(std::uint64_t p, std::size_t n); // as readable, with write access
bool rd(std::uint64_t p, void* out, std::size_t n);
std::uint64_t rp(std::uint64_t p); // the pointer at p, or 0

template <class T>
bool rd(std::uint64_t p, T& out)
{
    return rd(p, &out, sizeof out);
}

}
