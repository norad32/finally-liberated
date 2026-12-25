#include "fl/runtime.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>

TEST_CASE("Due_Should_ReturnFirstRegisteredTimer_If_SeveralAreReady", "[core][timer]")
{
    TimerQueue queue;
    Timer first;
    Timer second;
    queue.schedule(first, nullptr, 20, 0);
    queue.schedule(second, nullptr, 10, 0);

    int32_t elapsed{};
    CHECK(queue.due(20, elapsed) == &first);
}

TEST_CASE("Due_Should_ReportElapsedTime_If_MillisecondCounterWraps", "[core][timer]")
{
    TimerQueue queue;
    Timer timer;
    queue.schedule(timer, nullptr, 10, std::numeric_limits<uint32_t>::max() - 4);

    int32_t elapsed{};
    REQUIRE(queue.due(5, elapsed) == &timer);
    CHECK(elapsed == 10);
}

TEST_CASE("Due_Should_IgnoreOldDeadline_If_TimerIsRescheduled", "[core][timer]")
{
    TimerQueue queue;
    Timer timer;
    queue.schedule(timer, nullptr, 10, 0);
    queue.schedule(timer, nullptr, 20, 5);

    int32_t elapsed{};
    CHECK(queue.due(10, elapsed) == nullptr);
}

TEST_CASE("Cancel_Should_LeaveOtherReadyTimersAvailable", "[core][timer]")
{
    TimerQueue queue;
    Timer first;
    Timer second;
    queue.schedule(first, nullptr, 10, 0);
    queue.schedule(second, nullptr, 10, 0);
    first.cancel();

    int32_t elapsed{};
    CHECK(queue.due(10, elapsed) == &second);
}
