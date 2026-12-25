#pragma once

#include <list>
#include <new>

namespace sprite_art
{

// Unit links must survive insertion. The original caches insert at the
// head, so the most recently loaded matching sheet wins.
template <class T>
T * prepend(std::list<T> & cache) noexcept
{
    try
    {
        return &cache.emplace_front();
    }
    catch (const std::bad_alloc &)
    {
        return nullptr;
    }
}

} // namespace sprite_art
