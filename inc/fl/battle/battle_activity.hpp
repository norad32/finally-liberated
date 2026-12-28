#pragma once

#include <cstdint>
#include <utility>

// Saves store these numbers. docs/architecture.md shows how the activities follow each other.
enum class BattleActivity : uint8_t
{
    Idle = 0,
    Moving = 1,
    AwaitingImpact = 2,
    MovingBarrages = 3,
    FollowingShot = 4,
    FacingEnemy = 5,
    CloseCombat = 6,
    Pause = 7,
    FlyerCrashing = 8,
    FollowingShotToTile = 9,
    UnitDone = 10,
    MovingRoutedUnits = 11,
    Handover = 12,
    Barrage = 13,
    RotatingToFire = 15,
};

// The delay keeps counting down when the activity changes. Only the methods that call enter() set it.
class BattleActivityState
{
public:
    [[nodiscard]] BattleActivity current() const { return activity_; }
    [[nodiscard]] bool is(BattleActivity activity) const { return activity_ == activity; }
    [[nodiscard]] bool idle() const { return is(BattleActivity::Idle); }
    [[nodiscard]] int delay() const { return delay_; }
    [[nodiscard]] bool rotatingWith(int bank) const { return is(BattleActivity::RotatingToFire) && (bank_ == bank); }

    void rest() { activity_ = BattleActivity::Idle; }
    void move() { activity_ = BattleActivity::Moving; }
    void faceEnemy() { activity_ = BattleActivity::FacingEnemy; }
    void fight() { activity_ = BattleActivity::CloseCombat; }
    void awaitImpact() { activity_ = BattleActivity::AwaitingImpact; }
    void followToTile() { activity_ = BattleActivity::FollowingShotToTile; }
    void moveRoutedUnits() { activity_ = BattleActivity::MovingRoutedUnits; }
    void handOver() { activity_ = BattleActivity::Handover; }

    void rotateToFire(int bank)
    {
        activity_ = BattleActivity::RotatingToFire;
        bank_ = bank;
    }

    void activateMovingBarrages(bool moveRoutedUnitsAfterwards)
    {
        activity_ = BattleActivity::MovingBarrages;
        moveRoutedUnitsAfterMovingBarrages_ = moveRoutedUnitsAfterwards;
    }

    void finishMovingBarrages()
    {
        activity_ = moveRoutedUnitsAfterMovingBarrages_ ? BattleActivity::MovingRoutedUnits : BattleActivity::Handover;
    }

    void followShot(int ms) { enter(BattleActivity::FollowingShot, ms); }
    void followToTile(int ms) { enter(BattleActivity::FollowingShotToTile, ms); }
    void pause(int ms) { enter(BattleActivity::Pause, ms); }
    void finishUnit(int ms) { enter(BattleActivity::UnitDone, ms); }
    void crash() { enter(BattleActivity::FlyerCrashing, 0); }
    void repeatBarrage() { enter(BattleActivity::Barrage, 0); }
    void stop() { enter(BattleActivity::Idle, 0); }
    void resume(const BattleActivityState & earlier) { *this = earlier; }

    void wait(int ms) { delay_ = ms; }

    bool countDown(int ms)
    {
        if (delay_ <= 0)
        {
            return false;
        }

        delay_ = (delay_ > ms) ? delay_ - ms : 0;
        return delay_ == 0;
    }

    // The number the original uses. While a unit rotates to fire, it also holds the weapon bank.
    [[nodiscard]] int code() const
    {
        const unsigned number = std::to_underlying(activity_);
        return static_cast<int>(is(BattleActivity::RotatingToFire) ? number << (4U * static_cast<unsigned>(bank_)) : number);
    }

private:
    void enter(BattleActivity activity, int ms)
    {
        activity_ = activity;
        delay_ = ms;
    }

    BattleActivity activity_{};
    int bank_{};
    int delay_{};
    bool moveRoutedUnitsAfterMovingBarrages_{};
};
