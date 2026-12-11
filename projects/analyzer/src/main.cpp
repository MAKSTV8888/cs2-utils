// cs2-utils v2 — точка входа TUI.
//
// Пока это каркас интерфейса: раскладка, вкладки, консоль. Никакой логики
// анализа здесь нет. Данные демонстрационные, см. demo_data.cpp.

#include "app_state.h"
#include "ui/layout.h"
#include "ui/tabs.h"

#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

#include <string>
#include <vector>

using namespace ftxui;

int main() {
    app::State state;
    app::populateDemo(state);

    // ---- вкладки ----
    // Каждая вкладка — свой компонент, чтобы фокус и прокрутка не мешали
    // друг другу. Кнопки пока только пишут в консоль.

    auto builds = Renderer([&] { return ui::TabBuilds(state); });

    // Переключение билдов стрелками — единственная живая логика на весь каркас.
    builds = CatchEvent(builds, [&](Event e) {
        if (e == Event::ArrowDown) {
            if (state.selectedBuild + 1 < static_cast<int>(state.builds.size())) {
                ++state.selectedBuild;
                state.addLog(app::LogLevel::Info,
                             "выбран билд: " + state.builds[static_cast<size_t>(state.selectedBuild)].version);
            }
            return true;
        }
        if (e == Event::ArrowUp) {
            if (state.selectedBuild > 0) {
                --state.selectedBuild;
                state.addLog(app::LogLevel::Info,
                             "выбран билд: " + state.builds[static_cast<size_t>(state.selectedBuild)].version);
            }
            return true;
        }
        return false;
    });

    auto depots     = Renderer([&] { return ui::TabDepots(state); });
    auto structures = Renderer([&] { return ui::TabStructures(state); });
    auto convars    = Renderer([&] { return ui::TabConvars(state); });
    auto bridge     = Renderer([&] { return ui::TabBridge(state); });
    auto console    = Renderer([&] { return ui::TabConsole(state); });
    auto settings   = Renderer([&] { return ui::TabSettings(state); });

    auto tabContainer = Container::Tab(
        { builds, depots, structures, convars, bridge, console, settings },
        &state.activeTab);

    // Статусная строка и заголовок — вне вкладок, поэтому оборачиваем так.
    auto root = Renderer(tabContainer, [&] { return ui::RenderWindow(state); });

    // ---- глобальные клавиши ----
    root = CatchEvent(root, [&](Event e) {
        if (e == Event::Character('q') || e == Event::Character('Q')) {
            ScreenInteractive::Active()->Exit();
            return true;
        }
        // Tab / Shift+Tab — переключение вкладок
        if (e == Event::Tab) {
            state.activeTab = (state.activeTab + 1) % 7;
            return true;
        }
        if (e == Event::TabReverse) {
            state.activeTab = (state.activeTab + 6) % 7;
            return true;
        }
        // Цифры 1..7 — прямой переход
        if (e.is_character() && e.character().size() == 1) {
            char c = e.character()[0];
            if (c >= '1' && c <= '7') {
                state.activeTab = c - '1';
                return true;
            }
        }
        return false;
    });

    auto screen = ScreenInteractive::Fullscreen();
    screen.Loop(root);
    return 0;
}
