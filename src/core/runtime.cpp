#include "fl/runtime.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

namespace
{

constexpr int advance(Random & random) noexcept
{
    constexpr uint32_t multiplier = 1'103'515'245;
    constexpr uint32_t increment = 12'345;
    constexpr unsigned resultShift = 16;
    constexpr uint32_t resultMask = 0x7FFF;
    random.state = (random.state * multiplier) + increment;
    return static_cast<int>((random.state >> resultShift) & resultMask);
}

int observedDraw(Random & random, const char * site)
{
    const auto before = random.state;
    const auto result = advance(random);

    if (random.observe != nullptr)
    {
        random.observe(site, before, random.state, result);
    }

    return result;
}

} // namespace

int runtimeDraw(Random * random)
{
    return advance(*random);
}

int drawAt(Random * random, const char * site)
{
    return observedDraw(*random, site);
}

int battleDraw(Random * random)
{
    random->state = random->counter++;
    return advance(*random);
}

int battleDrawAt(Random * random, const char * site)
{
    if (random->observe != nullptr)
    {
        random->observe("next_seeded:1", random->state, random->counter, 0);
    }

    random->state = random->counter++;
    return observedDraw(*random, site);
}

void shuffleTracks(Random * random, int * playlist)
{
    constexpr size_t trackCount = 9;
    constexpr int firstTrack = 7;
    std::array<bool, trackCount> used{};
    const auto drawIndex = [random] { return static_cast<size_t>(observedDraw(*random, "setup_playlist:1")) % trackCount; };

    // Sampling without replacement still consumes duplicate draws.
    for (int & track : std::span<int, trackCount>{playlist, trackCount})
    {
        size_t index = drawIndex();

        while (used.at(index))
        {
            index = drawIndex();
        }

        used.at(index) = true;
        track = static_cast<int>(index) + firstTrack;
    }
}

Timer & Timer::operator=(Timer && other) noexcept
{
    // Registrations belong to the original enclosing object. The new
    // owner schedules its own callbacks only after publication.
    if (this != &other)
    {
        cancel();
        other.cancel();
        start_ = other.start_;
        period_ = other.period_;
        owner_ = nullptr;
    }

    return *this;
}

void Timer::cancel() noexcept
{
    if (queue_ == nullptr)
    {
        return;
    }

    Timer ** link = &queue_->first_;

    while (*link != this)
    {
        link = &(*link)->next_;
    }

    *link = next_;
    next_ = nullptr;
    queue_ = nullptr;
}

void TimerQueue::schedule(Timer & timer, void * owner, int32_t period, uint32_t now) noexcept
{
    timer.cancel();
    timer.owner_ = owner;
    timer.start_ = now;
    timer.period_ = period;
    timer.queue_ = this;
    Timer ** tail = &first_;

    while (*tail != nullptr)
    {
        tail = &(*tail)->next_;
    }

    *tail = &timer;
}

unsigned TimerQueue::size() const noexcept
{
    unsigned count = 0;

    for (const Timer * timer = first_; timer != nullptr; timer = timer->next_)
    {
        count++;
    }

    return count;
}

Timer * TimerQueue::due(uint32_t now, int32_t & elapsed) noexcept
{
    // Registration order, one event per poll, including backward jumps.
    for (Timer * timer = first_; timer != nullptr; timer = timer->next_)
    {
        const auto delta = std::bit_cast<int32_t>(now - timer->start_);

        if ((delta >= 0) && (delta < timer->period_))
        {
            continue;
        }

        elapsed = delta;
        timer->start_ = now;
        return timer;
    }

    return nullptr;
}
