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

int runtimeDraw(Random * random);
int drawAt(Random * random, const char * site);
int battleDraw(Random * random);
int battleDrawAt(Random * random, const char * site);

// Each roll starts from Random::counter.
class Dice
{
    Random * random_;

public:
    explicit Dice(Random & random) noexcept : random_{&random} {}
    int roll(const char * site) const { return battleDrawAt(random_, site); }
};

// Each battle roll restarts this stream, so both share one Random.
class CosmeticRandom
{
    Random * random_;

public:
    explicit CosmeticRandom(Random & random) noexcept : random_{&random} {}
    int draw(const char * site) const { return drawAt(random_, site); }
};

void shuffleTracks(Random * random, int * playlist);
