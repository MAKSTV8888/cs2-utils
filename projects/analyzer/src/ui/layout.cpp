// Сборка главного окна: заголовок, вкладки, статусная строка.

#include "layout.h"
#include "tabs.h"

#include <ftxui/dom/table.hpp>

namespace ui {

    using namespace ftxui;

    Element RenderWindow(app::State& s) {
        // --- заголовок ---
        Element header = hbox({
            text(" cs2-utils ") | bold | color(Color::CyanLight),
            text("v2") | dim,
            text("  "),
            separatorEmpty(),
            filler(),
            s.bridge.connected
                ? text(" IDA ● ") | color(Color::Green)
                : text(" IDA ○ ") | color(Color::GrayDark),
            text(" F1 справка ") | dim,
            text(" q выход ") | dim,
            }) | bgcolor(Color::GrayDark) | color(Color::White);

        // --- вкладки ---
        static const std::vector<std::string> tabs = {
            "Билды", "Депоты", "Структуры", "Конвары", "Плагин", "Консоль", "Настройки",
        };

        Elements tabBar;
        tabBar.push_back(text(" "));
        for (size_t i = 0; i < tabs.size(); ++i) {
            bool active = (static_cast<int>(i) == s.activeTab);
            Element t = text(" " + tabs[i] + " ");
            if (active)
                t = t | bold | bgcolor(Color::Cyan) | color(Color::Black);
            else
                t = t | color(Color::GrayLight);
            tabBar.push_back(std::move(t));
        }
        tabBar.push_back(filler());

        Element tabLine = hbox(std::move(tabBar)) | bgcolor(Color::GrayDark);

        // --- содержимое активной вкладки ---
        Element content;
        switch (s.activeTab) {
        case 0: content = TabBuilds(s);     break;
        case 1: content = TabDepots(s);     break;
        case 2: content = TabStructures(s); break;
        case 3: content = TabConvars(s);    break;
        case 4: content = TabBridge(s);     break;
        case 5: content = TabConsole(s);    break;
        case 6: content = TabSettings(s);   break;
        default: content = text(" ? ") | dim; break;
        }

        // --- статусная строка ---
        Element statusBar = hbox({
            text(" " + s.status + " "),
            filler(),
            text(" билдов: " + std::to_string(s.builds.size()) + " ") | dim,
            text(" │ "),
            s.bridge.connected
                ? text(" порт " + std::to_string(s.bridge.port) + " ") | color(Color::Green)
                : text(" порт — ") | dim,
            text(" │ "),
            text(" лог: " + std::to_string(s.log.size()) + " "),
            }) | bgcolor(Color::GrayDark) | color(Color::White);

        return vbox({
            header,
            tabLine,
            content | flex,
            statusBar,
            }) | border;
    }

} // namespace ui
