#include "fault_allocator.hpp"
#include <cstdlib>
#include <new>
namespace {
thread_local bool armed = false;
thread_local std::size_t remaining = 0;
void * allocate(std::size_t size) {
    if (armed) {
        if (!remaining) throw std::bad_alloc{};
        --remaining;
    }
    if (auto * p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc{};
}
}
void fault::arm(std::size_t n) noexcept { remaining = n; armed = true; }
void fault::disarm() noexcept { armed = false; }
void * operator new(std::size_t n) { return allocate(n); }
void * operator new[](std::size_t n) { return allocate(n); }
void operator delete(void * p) noexcept { std::free(p); }
void operator delete[](void * p) noexcept { std::free(p); }
void operator delete(void * p, std::size_t) noexcept { std::free(p); }
void operator delete[](void * p, std::size_t) noexcept { std::free(p); }
