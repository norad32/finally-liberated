#pragma once

#include <cstdint>
#include <utility>

struct Random
{
    uint32_t state{};
    uint32_t counter{};
    void (*observe)(const char * site, uint32_t before, uint32_t after, int value){};
};

class TimerQueue;

class Timer
{
    friend class TimerQueue;
    TimerQueue * queue_{};
    Timer * next_{};
    int32_t period_{};
    void * owner_{};
    uint32_t start_{};

public:
    [[nodiscard]] void * owner() const noexcept { return owner_; }
    [[nodiscard]] uint32_t start() const noexcept { return start_; }
    [[nodiscard]] int32_t period() const noexcept { return period_; }
    [[nodiscard]] bool isScheduled() const noexcept { return queue_ != nullptr; }
    Timer() = default;
    Timer(const Timer &) = delete;
    Timer & operator=(const Timer &) = delete;
    Timer(Timer && other) noexcept { *this = std::move(other); }
    Timer & operator=(Timer && other) noexcept;
    ~Timer() { cancel(); }
    void cancel() noexcept;
    void postpone(uint32_t ms) noexcept { start_ += ms; }
};

class TimerQueue
{
    friend class Timer;
    Timer * first_{};

public:
    TimerQueue() = default;
    TimerQueue(const TimerQueue &) = delete;
    TimerQueue & operator=(const TimerQueue &) = delete;
    TimerQueue(TimerQueue &&) = delete;
    TimerQueue & operator=(TimerQueue &&) = delete;

    ~TimerQueue()
    {
        while (first_ != nullptr)
        {
            first_->cancel();
        }
    }

    void schedule(Timer & timer, void * owner, int32_t period, uint32_t now) noexcept;
    [[nodiscard]] Timer * due(uint32_t now, int32_t & elapsed) noexcept;
    [[nodiscard]] unsigned size() const noexcept;
};

int runtimeDraw(Random * rng);
int drawAt(Random * rng, const char * site);
int battleDraw(Random * rng);
int battleDrawAt(Random * rng, const char * site);

// The dice of a battle. They depend only on Random::counter, so cosmetic draws never change them.
class Dice
{
    Random * rng_;

public:
    explicit Dice(Random & rng) noexcept : rng_{&rng} {}
    int roll(const char * site) const { return battleDrawAt(rng_, site); }
};

// Draws for the look and sound of a battle. Each battle roll also restarts this stream, so both
// have to share one Random.
class CosmeticRandom
{
    Random * rng_;

public:
    explicit CosmeticRandom(Random & rng) noexcept : rng_{&rng} {}
    int draw(const char * site) const { return drawAt(rng_, site); }
};

void shuffleTracks(Random * rng, int * playlist);
