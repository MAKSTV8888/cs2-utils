// Демонстрационные данные для каркаса интерфейса.
//
// Всё это будет заменено настоящими данными: билды и депоты — из Steam,
// модули — из скачанного депота, состояние моста — из сокета.
// Пока нужно, чтобы можно было увидеть и потрогать раскладку.

#include "app_state.h"

namespace app {

    void populateDemo(State& s) {
        s.builds = {
            { "1.42.0.1_Nov_30_2026", "30.11.2026", 2625928478418236338ULL, true,  true,  2190000000ULL },
            { "1.42.0.0_Nov_19_2026", "19.11.2026", 7851647903998529455ULL, true,  true,  2188000000ULL },
            { "1.41.9.3_Oct_28_2026", "28.10.2026", 1234567890123456789ULL, true,  false, 2175000000ULL },
            { "1.41.9.2_Oct_14_2026", "14.10.2026", 9876543210987654321ULL, false, false, 0ULL },
        };

        s.modules = {
            { "client.dll",        617000000ULL, true,  true  },
            { "server.dll",        533000000ULL, true,  true  },
            { "schemasystem.dll",    1200000ULL, true,  true  },
            { "engine2.dll",         9800000ULL, true,  false },
            { "tier0.dll",           3400000ULL, false, false },
            { "vscript.dll",         2100000ULL, false, false },
            { "materialsystem2.dll", 7400000ULL, false, false },
        };

        s.depots = {
            { 2347770, "client.dll + модули", "2625928478418236338", 645000000ULL,  true,  false, 100 },
            { 2347771, "server.dll",          "5847392018374652938", 533000000ULL,  true,  false, 100 },
            { 2347773, "остальные bin/win64", "1111222233334444555", 310000000ULL,  false, false, 0   },
            { 2347779, "ресурсы",             "",                    0ULL,          false, false, 0   },
        };

        s.bridge = { false, 0, "", "", "IDA не запущена" };

        s.addLog(LogLevel::Info,    "cs2-utils v2, каркас интерфейса");
        s.addLog(LogLevel::Info,    "билдов в кэше: 4");
        s.addLog(LogLevel::Success, "1.42.0.1_Nov_30_2026 — разметка есть");
        s.addLog(LogLevel::Warn,    "мост к IDA не подключён");
        s.addLog(LogLevel::Error,   "пример строки ошибки — красным");
        s.addLog(LogLevel::Info,    "[демо] данные ненастоящие, это макет");
    }

} // namespace app
