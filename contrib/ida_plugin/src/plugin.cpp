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

    // Файл, в который плагин пишет номер TCP-порта. Программа читает его,
    // чтобы найти мост, не спрашивая пользователя.
    std::string resolvePortFile() {
        char buf[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH)
            return "cs2_bridge.port";

        std::string dir(buf);
        dir += "\\cs2-utils";
        CreateDirectoryA(dir.c_str(), nullptr);
        return dir + "\\bridge.port";
    }

    struct plugin_ctx_t : public plugmod_t {
        bool started = false;

        plugin_ctx_t() {
            started = bridge::start(resolvePortFile());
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
    "Слушает 127.0.0.1 на случайном порту, номер порта пишет в\n"
    "%LOCALAPPDATA%\\cs2-utils\\bridge.port.\n"
    "\n"
    "Команды: ping, list_functions, read_bytes, goto, segments.\n",
    "cs2_bridge",
    ""
};
