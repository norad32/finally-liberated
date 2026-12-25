#pragma once

// Fixed widths and bounds of the version-1090 save records.
namespace slot_rules
{

inline constexpr int routeRuns = 8;
inline constexpr int mountSlots = 6;
inline constexpr int pageSlots = 10;
inline constexpr int formationWidth = 16;
inline constexpr int playerFields = 12;
inline constexpr int rosterPadding = 8;
inline constexpr int companyPadding = 14;
inline constexpr int lastHeading = 7;
inline constexpr unsigned coveredPose = 0x1000U;
inline constexpr int headerFields = 8;
inline constexpr int selectionBytes = 8;
inline constexpr int sessionHeaderBytes = 16;

inline constexpr unsigned reinforcedFlag = 16U;
inline constexpr int reinforced = reinforcedFlag;
inline constexpr int lastOffensiveStage = 8;
inline constexpr int defenseStage = 10;
inline constexpr int defenseSave = 0x44;
inline constexpr int reinforcedDefenseSave = 0x54;
inline constexpr int reinforcedSave = 20;
inline constexpr int targetStage = 9;
inline constexpr int initialStrength = 100;

} // namespace slot_rules
