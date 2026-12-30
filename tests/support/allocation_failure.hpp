#pragma once

#include <cstddef>

namespace test_support
{

// Reject one matching allocation on this thread. Zero matches any size.
class AllocationFailure
{
    bool triggered_{};

public:
    explicit AllocationFailure(size_t bytes = 0);
    ~AllocationFailure();
    AllocationFailure(const AllocationFailure &) = delete;
    AllocationFailure & operator=(const AllocationFailure &) = delete;
    AllocationFailure(AllocationFailure &&) = delete;
    AllocationFailure & operator=(AllocationFailure &&) = delete;
    [[nodiscard]] bool triggered() const { return triggered_; }
};

} // namespace test_support
