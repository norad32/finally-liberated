#pragma once

struct Button;

namespace ui
{

[[nodiscard]] bool loadButton(Button * button, const char * root, const char * name);

} // namespace ui
