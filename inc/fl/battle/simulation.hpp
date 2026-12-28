#pragma once

#include <cstdint>

struct BattleGame;

enum class BattleActivityResult : uint8_t
{
    Continue,
    Stop,
    Decide,
    Handover,
    Vanquished,
};

class StepView
{
public:
    StepView() = default;
    StepView(const StepView &) = delete;
    StepView & operator=(const StepView &) = delete;
    StepView(StepView &&) = delete;
    StepView & operator=(StepView &&) = delete;
    virtual ~StepView() = default;

    virtual void begin(int /*ms*/) {}
    virtual void beforePulses(int /*ms*/) {}
    virtual void afterPulses(int /*ms*/) {} // A field can start effects that already move in this step.
    virtual void afterShots() {}
    virtual void beforeUnits(int /*ms*/) {}
    virtual void afterUnits(int /*ms*/) {}
};

bool stepBattle(BattleGame & game, int ms, StepView & view);

BattleActivityResult dispatchActivity(BattleGame & game);
BattleActivityResult giveAiOrder(BattleGame & game);

bool advanceBattle(BattleGame & game);
