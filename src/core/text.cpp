#include "fl/text.hpp"
#include <string_view>

namespace
{

[[nodiscard]] constexpr int foldAscii(unsigned char value)
{
    return ((value >= 'A') && (value <= 'Z')) ? value + ('a' - 'A') : value;
}

} // namespace

int compareText(const char * left, const char * right)
{
    std::string_view firstText{left};
    std::string_view secondText{right};

    while (!firstText.empty() && !secondText.empty())
    {
        const int first = foldAscii(static_cast<unsigned char>(firstText.front()));
        const int second = foldAscii(static_cast<unsigned char>(secondText.front()));

        if (first != second)
        {
            return first - second;
        }

        firstText.remove_prefix(1);
        secondText.remove_prefix(1);
    }

    const int first = firstText.empty() ? 0 : foldAscii(static_cast<unsigned char>(firstText.front()));
    const int second = secondText.empty() ? 0 : foldAscii(static_cast<unsigned char>(secondText.front()));
    return first - second;
}
