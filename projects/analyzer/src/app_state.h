// Модель состояния приложения.
//
// Пока это только данные — логики нет. Смысл в том, чтобы UI было что
// рисовать, а потом эти же структуры заполнялись настоящим кодом.

#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace app {

    // Уровень строки в консоли — по нему красим вывод.
    enum class LogLevel {
        Info,
        Success,
        Warn,
        Error,
    };

    struct LogLine {
        LogLevel level = LogLevel::Info;
        std::string text;
    };

    // ---------------------------------------------------------------------
    // Билд игры
    // ---------------------------------------------------------------------
    struct Build {
        std::string version;        // "1.42.0.1_Nov_30_2026"
        std::string date;           // "30.11.2026"
        uint64_t    manifestId = 0; // id манифеста депота
        bool        analyzed   = false;
        bool        downloaded = false;
        uint64_t    sizeBytes  = 0;
    };

    // Модуль из билда (client.dll, server.dll, ...)
    struct Module {
        std::string name;
        uint64_t    sizeBytes = 0;
        bool        selected  = true; // брать ли в анализ
        bool        hasI64    = false; // есть ли разметка в пуле
    };

    // ---------------------------------------------------------------------
    // Депот
    // ---------------------------------------------------------------------
    struct Depot {
        int         id = 0;          // 2347770
        std::string name;            // "client.dll"
        std::string manifestId;      // последний известный манифест
        uint64_t    sizeOnDisk = 0;  // 0 — не скачан
        bool        downloaded = false;
        bool        downloading = false;
        int         progress = 0;    // проценты
    };

    // ---------------------------------------------------------------------
    // Состояние моста к IDA
    // ---------------------------------------------------------------------
    struct BridgeState {
        bool     connected = false;
        int      port      = 0;
        std::string idaVersion;
        std::string inputFile;   // какой .dll открыт в IDA
        std::string lastError;
    };

    // ---------------------------------------------------------------------
    // Общее состояние
    // ---------------------------------------------------------------------
    struct State {
        // вкладки
        int activeTab = 0;

        // данные
        std::vector<Build>  builds;
        int                 selectedBuild = 0;
        std::vector<Module> modules;
        std::vector<Depot>  depots;
        BridgeState         bridge;

        // консоль
        std::deque<LogLine> log;
        bool                logAutoscroll = true;
        bool                logShowInfo    = true;
        bool                logShowSuccess = true;
        bool                logShowWarn    = true;
        bool                logShowError   = true;
        std::string         logFilter;

        // настройки (черновик — пока не применяются)
        std::string idaPath;
        std::string dataDir;
        std::string language = "ru";
        int         historyDays = 365;

        // статусная строка
        std::string status = "готово";

        // модальное окно настроек
        bool showSettings = false;

        void addLog(LogLevel lvl, std::string text) {
            log.push_back({ lvl, std::move(text) });
            // Держим разумный хвост, иначе длинная сессия съест память.
            constexpr size_t kMaxLines = 5000;
            while (log.size() > kMaxLines)
                log.pop_front();
        }
    };

    // Заглушка: заполняет состояние демонстрационными данными,
    // чтобы интерфейс не был пустым при первом запуске.
    void populateDemo(State& s);

} // namespace app
