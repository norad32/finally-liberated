#pragma once

// Fixed widths and bounds of the version-1090 save records.
namespace slot_rules
{

inline constexpr int routeRuns = 8;
inline constexpr int variableMount = 1106;
inline constexpr int mountSlots = 6;
inline constexpr int pageSlots = 10;
inline constexpr int formationWidth = 16;
inline constexpr unsigned spent = 0x80U;
inline constexpr int lastHeading = 7;
inline constexpr unsigned coveredPose = 0x1000U;
inline constexpr int selectionBytes = 8;
inline constexpr int sessionHeaderBytes = 16;

inline constexpr int factionSum = 3401;
inline constexpr int maxBudget = 8000;
inline constexpr int computerBudget = 3000;
inline constexpr int defaultMap = 800;

inline constexpr unsigned reinforcedFlag = 16U;
inline constexpr int reinforced = reinforcedFlag;
inline constexpr int lastOffensiveStage = 8;
inline constexpr int defenseStage = 10;
inline constexpr int defenseSave = 0x44;
inline constexpr int reinforcedDefenseSave = 0x54;
inline constexpr int reinforcedSave = 20;
inline constexpr int targetStage = 9;
inline constexpr int initialStrength = 100;
inline constexpr int regionLimit = 36;
inline constexpr int frontier = 34;
inline constexpr int frontierScenario = 811;
inline constexpr int defenseScenario = 0x2300;
inline constexpr int campaignDifficulty = 75;
inline constexpr int firstReinforcement = 5;

} // namespace slot_rules
