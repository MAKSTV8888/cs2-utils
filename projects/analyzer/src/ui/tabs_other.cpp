// Остальные вкладки: Депоты, Структуры, Конвары, Плагин, Консоль, Настройки.
//
// Всё в одном файле, потому что каждая вкладка пока короткая. Когда
// начнётся настоящая логика — разнесём по файлам.

#include "tabs.h"

#include <ftxui/dom/table.hpp>

#include <cstdio>

namespace ui {

    using namespace ftxui;

    namespace {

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

    // ---------------------------------------------------------------------
    Element TabDepots(app::State& s) {
        // Таблица с Element'ами — чтобы покрасить статус.
        std::vector<std::vector<Element>> all;
        all.push_back({
            text("депот") | bold, text("что внутри") | bold,
            text("манифест") | bold, text("на диске") | bold, text("статус") | bold,
            });

        for (const auto& d : s.depots) {
            std::string status;
            if (d.downloading)
                status = "качается " + std::to_string(d.progress) + "%";
            else if (d.downloaded)
                status = "скачан";
            else
                status = "нет";

            all.push_back({
                text(std::to_string(d.id)),
                text(d.name),
                text(d.manifestId.empty() ? "—" : d.manifestId),
                text(humanSize(d.sizeOnDisk)),
                text(status) | (d.downloaded ? color(Color::Green) : color(Color::GrayDark)),
                });
        }

        auto t = Table(std::move(all));
        t.SelectAll().Border(LIGHT);
        t.SelectColumn(3).Decorate([](Element e) { return hbox({ filler(), e }); });

        Element total = vbox({
            text(" действия ") | dim,
            hbox({
                text(" [Скачать выбранное] "),
                text(" [Удалить] "),
                text(" [Проверить обновления] "),
                }),
            separatorEmpty(),
            hbox({
                text(" период: "),
                text(" [1 месяц] "),
                text(" [1 год] "),
                text(" [всё] ") | bgcolor(Color::GrayDark) | color(Color::White),
                }),
            separatorEmpty(),
            text(" итого на диске: 1.40 ГБ ") | dim,
            });

        return vbox({ t.Render(), separatorEmpty(), total }) | frame;
    }

    // ---------------------------------------------------------------------
    Element TabStructures(app::State& s) {
        // Дерево классов слева, поля справа. Пока — дерево-заглушка.
        auto tree = vbox({
            text(" SchemaSystem ") | bold,
            text("  ├ C_BaseEntity        1 248 полей"),
            text("  ├ C_BasePlayer        986 полей"),
            text("  ├ C_CSPlayerPawn      742 поля"),
            text("  ├ C_CSWeaponBase      310 полей"),
            text("  └ CNetworkSystem       84 поля"),
            separatorEmpty(),
            text(" сравнение: ") | dim,
            text("  1.42.0.0 → 1.42.0.1"),
            text("  добавлено:  3 поля") | color(Color::Green),
            text("  удалено:    1 поле") | color(Color::Red),
            text("  сдвинуто:   7 полей") | color(Color::Yellow),
            });

        auto fields = Table({
            { "поле", "тип", "смещение", "было" },
            { "m_iHealth",     "int32", "0x0340", "0x0338" },
            { "m_flFlashBang", "float", "0x04A8", "0x04A8" },
            { "m_vecVelocity", "vec3",  "0x05C0", "—"        },
            });
        fields.SelectAll().Border(LIGHT);
        fields.SelectRow(0).Decorate(bold);

        return hbox({
            vbox(std::move(tree)) | border | size(WIDTH, EQUAL, 40),
            fields.Render() | flex,
            });
    }

    // ---------------------------------------------------------------------
    Element TabConvars(app::State& s) {
        auto t = Table({
            { "имя", "значение по умолчанию", "флаги" },
            { "sv_cheats",        "0",    "replicated" },
            { "mp_freezetime",    "15",   "game, replicated" },
            { "cl_showpos",       "0",    "client" },
            { "fps_max",          "400",  "client, archive" },
            { "sv_maxupdaterate", "64",   "replicated" },
            });
        t.SelectAll().Border(LIGHT);
        t.SelectRow(0).Decorate(bold);

        return vbox({
            hbox({
                text(" фильтр: "),
                text("[__________________]") | dim,
                text("  найдено: 4 812 ") | dim,
                }),
            separatorEmpty(),
            t.Render(),
            }) | frame;
    }

    // ---------------------------------------------------------------------
    Element TabBridge(app::State& s) {
        const auto& b = s.bridge;

        Element status = b.connected
            ? text(" ● подключено ") | color(Color::Green)
            : text(" ● не подключено ") | color(Color::Red);

        auto info = Table({
            { "поле", "значение" },
            { "состояние", b.connected ? "подключено" : "нет связи" },
            { "порт",      b.port ? std::to_string(b.port) : "—" },
            { "IDA",       b.idaVersion.empty() ? "—" : b.idaVersion },
            { "открыт файл", b.inputFile.empty() ? "—" : b.inputFile },
            });
        info.SelectAll().Border(LIGHT);
        info.SelectRow(0).Decorate(bold);

        Element err = b.lastError.empty()
            ? text("")
            : text(" ошибка: " + b.lastError) | color(Color::Red);

        return vbox({
            hbox({ text(" мост к IDA "), status }),
            separator(),
            info.Render() | size(WIDTH, EQUAL, 70),
            separatorEmpty(),
            err,
            separatorEmpty(),
            text(" действия ") | dim,
            hbox({
                text(" [Открыть IDA с базой] "),
                text(" [Переподключиться] "),
                text(" [Открыть в IDA выбранную функцию] ") | (b.connected ? nothing : dim),
                }),
            separatorEmpty(),
            text(" плагин: cs2_bridge_9.dll, слушает 127.0.0.1 ") | dim,
            }) | frame;
    }

    // ---------------------------------------------------------------------
    Element TabConsole(app::State& s) {
        Elements lines;

        for (const auto& l : s.log) {
            // Фильтры по уровню
            if (l.level == app::LogLevel::Info    && !s.logShowInfo)    continue;
            if (l.level == app::LogLevel::Success && !s.logShowSuccess) continue;
            if (l.level == app::LogLevel::Warn    && !s.logShowWarn)    continue;
            if (l.level == app::LogLevel::Error   && !s.logShowError)   continue;

            // Фильтр по подстроке
            if (!s.logFilter.empty() && l.text.find(s.logFilter) == std::string::npos)
                continue;

            Element prefix;
            Element body;
            switch (l.level) {
            case app::LogLevel::Info:
                prefix = text("[ ] ") | color(Color::GrayDark);
                body   = text(l.text);
                break;
            case app::LogLevel::Success:
                prefix = text("[+] ") | color(Color::Green);
                body   = text(l.text) | color(Color::GreenLight);
                break;
            case app::LogLevel::Warn:
                prefix = text("[!] ") | color(Color::Yellow);
                body   = text(l.text) | color(Color::Yellow);
                break;
            case app::LogLevel::Error:
                prefix = text("[x] ") | color(Color::Red);
                body   = text(l.text) | color(Color::RedLight);
                break;
            }

            lines.push_back(hbox({ prefix, body }));
        }

        if (lines.empty())
            lines.push_back(text("  пусто ") | dim);

        Element body = vbox(std::move(lines));

        // Автоскролл к последней строке
        if (s.logAutoscroll)
            body = body | focusPositionRelative(0.f, 1.f);

        Element toolbar = hbox({
            text(" фильтр: "),
            text("[" + s.logFilter + "]") | dim,
            separatorEmpty(),
            s.logShowInfo    ? text(" инфо ")    | bgcolor(Color::GrayDark) : text(" инфо ") | dim,
            text(" "),
            s.logShowSuccess ? text(" успех ")   | bgcolor(Color::Green)    : text(" успех ") | dim,
            text(" "),
            s.logShowWarn    ? text(" предупр ") | bgcolor(Color::Yellow)   : text(" предупр ") | dim,
            text(" "),
            s.logShowError   ? text(" ошибки ")  | bgcolor(Color::Red)      : text(" ошибки ") | dim,
            separatorEmpty(),
            s.logAutoscroll  ? text(" [v] автоскролл ") | color(Color::Green)
                             : text(" [ ] автоскролл ") | color(Color::GrayDark),
            filler(),
            text(std::to_string(s.log.size()) + " строк ") | dim,
            });

        return vbox({
            toolbar,
            separator(),
            body | flex | vscroll_indicator | frame,
            });
    }

    // ---------------------------------------------------------------------
    Element TabSettings(app::State& s) {
        auto row = [](std::string label, std::string value) {
            return hbox({
                text(label) | size(WIDTH, EQUAL, 22),
                text("[" + value + "]") | flex,
                });
            };

        return vbox({
            text(" общие ") | bold,
            row("путь к IDA",      s.idaPath.empty() ? "не задан" : s.idaPath),
            row("папка данных",    s.dataDir.empty() ? "D:\\cs2-utils" : s.dataDir),
            row("язык",            s.language),
            row("глубина истории", std::to_string(s.historyDays) + " дн."),
            separatorEmpty(),
            text(" хранилище ") | bold,
            row("пул объектов",    "data\\pool"),
            row("горячий кэш",     "data\\hot, лимит 40 ГБ"),
            row("сжатие",          "zstd"),
            separatorEmpty(),
            text(" Steam ") | bold,
            row("аккаунт",         "не выполнен вход"),
            row("app id",          "730"),
            separatorEmpty(),
            text(" действия ") | dim,
            hbox({
                text(" [Сохранить] "),
                text(" [Найти IDA автоматически] "),
                text(" [Войти в Steam] "),
                }),
            text(" настройки пока не сохраняются — это каркас ") | dim,
            }) | frame;
    }

} // namespace ui
