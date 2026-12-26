#pragma once

#include <cstdint>
#include <utility>

// Saves store these numbers. docs/architecture.md shows how the phases follow each other.
enum class Phase : uint8_t
{
    Idle = 0,
    Moving = 1,
    AwaitingImpact = 2,
    FieldsActive = 3,
    FollowingShot = 4,
    FacingEnemy = 5,
    CloseCombat = 6,
    Pause = 7,
    AircraftCrashing = 8,
    FollowingShotToTile = 9,
    UnitDone = 10,
    Withdrawing = 11,
    Handover = 12,
    Barrage = 13,
    TurningToFire = 15,
};

// The delay keeps counting down when the phase changes. Only the methods that call enter() set it.
class BattlePhase
{
public:
    [[nodiscard]] Phase current() const { return phase_; }
    [[nodiscard]] bool is(Phase phase) const { return phase_ == phase; }
    [[nodiscard]] bool idle() const { return is(Phase::Idle); }
    [[nodiscard]] int delay() const { return delay_; }
    [[nodiscard]] bool turningWith(int bank) const { return is(Phase::TurningToFire) && (bank_ == bank); }

    void rest() { phase_ = Phase::Idle; }
    void move() { phase_ = Phase::Moving; }
    void faceEnemy() { phase_ = Phase::FacingEnemy; }
    void fight() { phase_ = Phase::CloseCombat; }
    void awaitImpact() { phase_ = Phase::AwaitingImpact; }
    void followToTile() { phase_ = Phase::FollowingShotToTile; }
    void withdraw() { phase_ = Phase::Withdrawing; }
    void handOver() { phase_ = Phase::Handover; }

    void turnToFire(int bank)
    {
        phase_ = Phase::TurningToFire;
        bank_ = bank;
    }

    void activateFields(bool withdrawAfterwards)
    {
        phase_ = Phase::FieldsActive;
        withdrawAfterFields_ = withdrawAfterwards;
    }

    void finishFields() { phase_ = withdrawAfterFields_ ? Phase::Withdrawing : Phase::Handover; }

    void followShot(int ms) { enter(Phase::FollowingShot, ms); }
    void followToTile(int ms) { enter(Phase::FollowingShotToTile, ms); }
    void pause(int ms) { enter(Phase::Pause, ms); }
    void finishUnit(int ms) { enter(Phase::UnitDone, ms); }
    void crash() { enter(Phase::AircraftCrashing, 0); }
    void repeatBarrage() { enter(Phase::Barrage, 0); }
    void stop() { enter(Phase::Idle, 0); }
    void resume(const BattlePhase & earlier) { *this = earlier; }

    void wait(int ms) { delay_ = ms; }

    // True once, when the delay ends.
    bool countDown(int ms)
    {
        if (delay_ <= 0)
        {
            return false;
        }

        delay_ = (delay_ > ms) ? delay_ - ms : 0;
        return delay_ == 0;
    }

    // The number the original uses. While a unit turns to fire, it also holds the weapon bank.
    [[nodiscard]] int code() const
    {
        const unsigned number = std::to_underlying(phase_);
        return static_cast<int>(is(Phase::TurningToFire) ? number << (4U * static_cast<unsigned>(bank_)) : number);
    }

private:
    void enter(Phase phase, int ms)
    {
        phase_ = phase;
        delay_ = ms;
    }

    Phase phase_{};
    int bank_{};
    int delay_{};
    bool withdrawAfterFields_{};
};
