#include "support/allocation_failure.hpp"
#include <cstddef>
#include <new>

namespace
{

thread_local size_t rejectedSize{};
thread_local bool * triggered{};

} // namespace

extern "C" void * allocateNormally(size_t bytes) asm("__real__Znwm");
extern "C" void * allocateForTest(size_t bytes) asm("__wrap__Znwm");

void * allocateForTest(size_t bytes)
{
    if ((triggered != nullptr) && ((rejectedSize == 0) || (rejectedSize == bytes)))
    {
        *triggered = true;
        triggered = nullptr;
        throw std::bad_alloc{};
    }

    return allocateNormally(bytes);
}

namespace test_support
{

AllocationFailure::AllocationFailure(size_t bytes)
{
    rejectedSize = bytes;
    ::triggered = &triggered_;
}

AllocationFailure::~AllocationFailure()
{
    ::triggered = nullptr;
}

} // namespace test_support
