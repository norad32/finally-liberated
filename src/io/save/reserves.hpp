#pragma once

#include <cstdint>
#include <span>

struct Catalog;
struct MatchState;
struct Reader;
struct ReserveList;

namespace save_io
{

struct Writer;

void writeReserves(Writer & writer, const MatchState & match);
[[nodiscard]] bool readReserves(Reader & reader, MatchState & match, const Catalog & catalog);

// The roster writer supplies one complete company, including its detachments.
void storeTransferredCompany(ReserveList & list, std::span<const uint8_t> packed, uint8_t region);

} // namespace save_io
