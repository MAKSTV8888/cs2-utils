// Точка входа плагина cs2_bridge для IDA.
//
// Задача плагина — только то, чего нет в GameTracking-CS2: доступ к базе IDA
// и возможность прыгнуть на адрес из внешней программы. Конвары, схемы,
// интерфейсы и netvars берутся из GitHub и сюда не тащятся.

#include <ida.hpp>
#include <idp.hpp>
#include <loader.hpp>
#include <kernwin.hpp>

#include <windows.h>

#include <bridge.h>

#include <string>

namespace {

    // Куда плагин пишет номер TCP-порта.
    //
    // Плагин сам ничего не выбирает и никаких папок не создаёт. Путь приходит
    // от нашей программы через переменную окружения при запуске IDA:
    //   CS2_BRIDGE_PORT_FILE=<temp нашей программы>\bridge.port
    //
    // Нет переменной — порт не пишется никуда. Это штатный режим, когда IDA
    // открыта вручную, без программы.
    //
    // %APPDATA%, %LOCALAPPDATA%, IDAUSR и %TEMP% не используются: файлы
    // создаются только в папке нашей программы и рядом с плагином.
    std::string resolvePortFile() {
        char buf[MAX_PATH]{};

        DWORD n = GetEnvironmentVariableA("CS2_BRIDGE_PORT_FILE", buf, MAX_PATH);
        if (n > 0 && n < MAX_PATH)
            return std::string(buf);

        return {};
    }

    struct plugin_ctx_t : public plugmod_t {
        bool started = false;

        plugin_ctx_t() {
            std::string portFile = resolvePortFile();
            if (portFile.empty()) {
                // Запущено вручную, без нашей программы — только слушаем порт,
                // файл с номером не нужен.
                msg("[cs2_bridge] CS2_BRIDGE_PORT_FILE не задан, "
                    "порт будет только в этом окне\n");
            }

            started = bridge::start(portFile);
            if (!started)
                msg("[cs2_bridge] не удалось поднять сервер\n");
        }

        ~plugin_ctx_t() override {
            if (started)
                bridge::stop();
        }

        bool idaapi run(size_t) override {
            // Плагин запускается сам при загрузке базы, но если сервер упал —
            // попробуем поднять его по нажатию в меню.
            if (!bridge::isRunning()) {
                started = bridge::start(resolvePortFile());
                if (!started) {
                    warning("cs2_bridge: не удалось поднять сервер на 127.0.0.1");
                    return false;
                }
            }
            msg("[cs2_bridge] активен, порт в файле %s\n", resolvePortFile().c_str());
            return true;
        }
    };

} // namespace

plugmod_t* idaapi init() {
    return new plugin_ctx_t;
}

plugin_t PLUGIN = {
    IDP_INTERFACE_VERSION,
    PLUGIN_MULTI,           // несколько баз в одном процессе IDA
    init,
    nullptr,                // term — для PLUGIN_MULTI обязан быть nullptr
    nullptr,                // run  — для PLUGIN_MULTI обязан быть nullptr
    "cs2_bridge: мост к cs2-utils",   // комментарий в статусной строке
    "Мост между cs2-utils и открытой базой IDA.\n"
    "\n"
    "Слушает 127.0.0.1 на случайном порту. Файл с номером порта пишет\n"
    "по пути из переменной окружения CS2_BRIDGE_PORT_FILE, которую задаёт\n"
    "программа cs2-utils. Если переменной нет — файл не создаётся вообще,\n"
    "номер порта виден только в Output window.\n"
    "\n"
    "Команды: ping, list_functions, read_bytes, goto, segments.\n",
    "cs2_bridge",
    ""
};
