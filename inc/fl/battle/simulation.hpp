#pragma once

#include <cstdint>

struct BattleGame;

enum class PhaseResult : uint8_t
{
    Continue,
    Stop,
    Decide, // The computer gives its next order.
    Handover,
    Vanquished, // The result is known and shown.
};

// What the screen does between the rules of one step. A battle without a screen does nothing.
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

// Returns false once the battle is closed.
bool stepBattle(BattleGame & game, int ms, StepView & view);

// Starts the next action of the current phase, every 200 ms.
PhaseResult dispatchPhase(BattleGame & game);
PhaseResult giveAiOrder(BattleGame & game);

// Advances a battle without a screen by one step, turn cards included. Returns false once it is over.
bool advanceBattle(BattleGame & game);
