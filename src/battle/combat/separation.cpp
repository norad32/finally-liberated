#include "battle/combat/separation.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"

int combat::separation(const Unit & left, const Unit & right)
{
    return staggeredDistance(left.position, right.position);
}
