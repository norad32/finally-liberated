#pragma once

// Fixed widths and bounds of the version-1090 save records.
namespace slot_rules
{

inline constexpr int structureNameBytes = 8;
inline constexpr int routeRuns = 8;
inline constexpr int mountSlots = 6;
inline constexpr int pageSlots = 10;
inline constexpr int formationWidth = 16;
inline constexpr int playerFields = 12;
inline constexpr int rosterPadding = 8;
inline constexpr int companyPadding = 14;
inline constexpr int battleFields = 11;
inline constexpr int lastHeading = 7;
inline constexpr unsigned coveredPose = 0x1000U;
inline constexpr int headerFields = 8;
inline constexpr int selectionBytes = 8;
inline constexpr int sessionHeaderBytes = 16;

} // namespace slot_rules
