// Главное окно: заголовок + вкладки + статусная строка.

#pragma once

#include "../app_state.h"

#include <ftxui/dom/elements.hpp>

namespace ui {

    ftxui::Element RenderWindow(app::State& s);

} // namespace ui
