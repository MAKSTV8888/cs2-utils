// Отрисовка вкладок.
//
// Каждая функция получает состояние и возвращает Element — то, что FTXUI
// нарисует в области вкладки. Никакой логики здесь нет: только раскладка
// и подписи. Кнопки пока ничего не делают, кроме записи в консоль.

#pragma once

#include "../app_state.h"

#include <ftxui/dom/elements.hpp>

namespace ui {

    ftxui::Element TabBuilds(app::State& s);
    ftxui::Element TabDepots(app::State& s);
    ftxui::Element TabStructures(app::State& s);
    ftxui::Element TabConvars(app::State& s);
    ftxui::Element TabBridge(app::State& s);
    ftxui::Element TabConsole(app::State& s);
    ftxui::Element TabSettings(app::State& s);

} // namespace ui
