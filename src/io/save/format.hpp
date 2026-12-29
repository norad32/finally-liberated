#pragma once

namespace slot_rules
{

inline constexpr int routeRuns = 8;
inline constexpr int weaponSlots = 6;
inline constexpr int pageSlots = 10;
inline constexpr int lineFormation = 16;
inline constexpr int lastFacing = 7;
inline constexpr unsigned entrenchedPose = 0x1000U;
inline constexpr int selectionBytes = 8;
inline constexpr int sessionHeaderBytes = 16;

inline constexpr int maxResourcePoints = 8000;
inline constexpr int defaultMap = 800;

inline constexpr unsigned reinforcedFlag = 16U;
inline constexpr int reinforced = reinforcedFlag;
inline constexpr int lastCounterattackTurn = 8;
inline constexpr int defenceTurn = 10;
inline constexpr int defenceSave = 0x44;
inline constexpr int reinforcedDefenceSave = 0x54;
inline constexpr int reinforcedSave = 20;
inline constexpr int targetCampaignTurn = 9;
inline constexpr int initialStrength = 100;
inline constexpr int regionLimit = 36;
inline constexpr int frontier = 34;
inline constexpr int frontierScenario = 811;
inline constexpr int defenceScenario = 0x2300;
inline constexpr int campaignDifficulty = 75;
inline constexpr int firstReinforcement = 5;

} // namespace slot_rules
