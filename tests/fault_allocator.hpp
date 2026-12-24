#pragma once
#include <cstddef>
namespace fault {
// Only the dedicated test executable replaces ordinary global allocation.
// Thread-local and active only during a synchronous operation under test.
void arm(std::size_t successful_allocations) noexcept;
void disarm() noexcept;
}
