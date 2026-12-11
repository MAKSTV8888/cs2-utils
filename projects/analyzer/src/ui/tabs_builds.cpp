// Вкладка «Билды»: список билдов слева, модули и действия справа.

#include "tabs.h"

#include <ftxui/dom/table.hpp>

namespace ui {

    using namespace ftxui;

    namespace {

        // Человекочитаемый размер. 2 190 000 000 → "2.04 ГБ"
        std::string humanSize(uint64_t bytes) {
            if (bytes == 0)
                return "—";
            const char* units[] = { "Б", "КБ", "МБ", "ГБ" };
            double v = static_cast<double>(bytes);
            int u = 0;
            while (v >= 1024.0 && u < 3) {
                v /= 1024.0;
                ++u;
            }
            char buf[32];
            snprintf(buf, sizeof(buf), "%.2f %s", v, units[u]);
            return buf;
        }

    } // namespace

    Element TabBuilds(app::State& s) {
        // --- слева: список билдов ---
        Elements rows;
        rows.push_back(text(" билд") | bold);
        rows.push_back(separator());

        for (size_t i = 0; i < s.builds.size(); ++i) {
            const auto& b = s.builds[i];
            bool sel = (static_cast<int>(i) == s.selectedBuild);

            std::string mark = b.analyzed ? "✓ " : "· ";
            Element line = hbox({
                text(sel ? ">" : " ") | color(Color::Yellow),
                text(" " + mark) | (b.analyzed ? color(Color::Green) : color(Color::GrayDark)),
                text(b.version),
                });

            if (sel)
                line = line | bgcolor(Color::GrayDark) | color(Color::White);

            rows.push_back(std::move(line));
        }

        Element left = vbox(std::move(rows)) | border | size(WIDTH, EQUAL, 34);

        // --- справа: подробности выбранного билда ---
        Element right = text(" выберите билд ") | dim;

        if (s.selectedBuild >= 0 && s.selectedBuild < static_cast<int>(s.builds.size())) {
            const auto& b = s.builds[static_cast<size_t>(s.selectedBuild)];

            auto info = Table({
                { "поле", "значение" },
                { "версия",   b.version },
                { "дата",     b.date },
                { "манифест", std::to_string(b.manifestId) },
                { "размер",   humanSize(b.sizeBytes) },
                { "скачан",   b.downloaded ? "да" : "нет" },
                { "разметка", b.analyzed ? "есть" : "нет" },
                });
            info.SelectAll().Border(LIGHT);
            info.SelectRow(0).Decorate(bold);

            // --- модули ---
            Element mods = text(" модули ") | dim;
            if (b.downloaded) {
                Elements mrows;
                mrows.push_back(hbox({
                    text("  ") , text("взять") | bold | size(WIDTH, EQUAL, 7),
                    text("модуль") | bold | size(WIDTH, EQUAL, 24),
                    text("размер") | bold | size(WIDTH, EQUAL, 12),
                    text("разметка") | bold,
                    }));
                mrows.push_back(separator());

                for (auto& m : s.modules) {
                    mrows.push_back(hbox({
                        text(m.selected ? "  [x] " : "  [ ] ") |
                            (m.selected ? color(Color::Green) : color(Color::GrayDark)),
                        text(m.name) | size(WIDTH, EQUAL, 24),
                        text(humanSize(m.sizeBytes)) | size(WIDTH, EQUAL, 12),
                        m.hasI64 ? text("есть") | color(Color::Green)
                                 : text("нет") | color(Color::GrayDark),
                        }));
                }
                mods = vbox(std::move(mrows));
            }
            else {
                mods = text(" модули скрыты: билд не скачан ") | dim;
            }

            right = vbox({
                info.Render() | size(WIDTH, EQUAL, 52),
                separatorEmpty(),
                text(" действия ") | dim,
                hbox({
                    text(" [Анализировать] "),
                    text(" [Заново] "),
                    text(" [Скачать] ") | (b.downloaded ? dim : nothing),
                    text(" [Удалить] ") | (b.downloaded ? nothing : dim),
                    }),
                separatorEmpty(),
                mods,
                }) | frame;
        }

        return hbox({
            left,
            separator(),
            right | flex,
            });
    }

} // namespace ui
