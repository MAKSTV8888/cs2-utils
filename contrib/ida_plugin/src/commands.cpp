// Команды моста.
//
// Пока реализованы только те, которых нет в DumpSource2 с GitHub: работа
// с базой IDA. Конвары, схемы, интерфейсы берутся из репозитория
// SteamTracking/GameTracking-CS2 и здесь не дублируются.

#include <commands.h>
#include <json_wire.h>

#include <ida.hpp>
#include <idp.hpp>
#include <bytes.hpp>
#include <funcs.hpp>
#include <name.hpp>
#include <kernwin.hpp>
#include <auto.hpp>
#include <segment.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace commands {
    namespace {

        // --- команды ---

        std::string cmdPing(const std::string& id) {
            // get_kernel_version заполняет буфер, а не возвращает указатель.
            char idaVersion[64]{};
            get_kernel_version(idaVersion, sizeof(idaVersion));
            idaVersion[sizeof(idaVersion) - 1] = '\0';

            // get_input_file_path тоже пишет в буфер.
            char input[MAXSTR];
            input[0] = '\0';
            get_input_file_path(input, sizeof(input));

            std::string result = "{\"version\":" + str(CS2_BRIDGE_VERSION) +
                                 ",\"ida\":" + str(idaVersion) +
                                 ",\"input\":" + str(std::string(input)) +
                                 ",\"imagebase\":" + num(get_imagebase()) +
                                 ",\"autoanalysis\":" +
                                 std::string(auto_is_ok() ? "true" : "false") + "}";
            return ok(id, result);
        }

        // Список функций с фильтром по имени. Ограничен count, чтобы не
        // отдавать 100 000 имён одной строкой.
        std::string cmdListFunctions(const std::string& id, const std::string& req) {
            std::string filter = getString(req, "filter");
            unsigned long long limit = getNumber(req, "limit", 500);
            if (limit == 0 || limit > 5000)
                limit = 5000;

            std::string out = "[";
            size_t found = 0;
            size_t total = 0;

            for (size_t i = 0; i < get_func_qty(); ++i) {
                func_t* f = getn_func(i);
                if (!f)
                    continue;
                ++total;

                qstring name;
                get_func_name(&name, f->start_ea);
                std::string s(name.c_str());

                if (!filter.empty() && s.find(filter) == std::string::npos)
                    continue;

                if (found >= limit)
                    continue;

                if (found > 0)
                    out += ",";
                out += "{\"ea\":" + num(f->start_ea) +
                       ",\"end\":" + num(f->end_ea) +
                       ",\"name\":" + str(s) + "}";
                ++found;
            }
            out += "]";

            std::string result = "{\"total\":" + num(total) +
                                 ",\"returned\":" + num(found) +
                                 ",\"truncated\":" + (found >= limit ? "true" : "false") +
                                 ",\"functions\":" + out + "}";
            return ok(id, result);
        }

        std::string cmdReadBytes(const std::string& id, const std::string& req) {
            unsigned long long ea = getNumber(req, "ea", 0);
            unsigned long long len = getNumber(req, "len", 16);
            if (len == 0 || len > 4096)
                len = 4096;

            std::string hex;
            hex.reserve(static_cast<size_t>(len) * 2);
            static const char* d = "0123456789abcdef";

            for (unsigned long long i = 0; i < len; ++i) {
                if (!is_loaded(static_cast<ea_t>(ea + i))) {
                    // За пределами сегмента дальше читать нечего.
                    len = i;
                    break;
                }
                unsigned char b = get_byte(static_cast<ea_t>(ea + i));
                hex.push_back(d[b >> 4]);
                hex.push_back(d[b & 0xF]);
            }

            std::string result = "{\"ea\":" + num(ea) +
                                 ",\"len\":" + num(len) +
                                 ",\"hex\":" + str(hex) + "}";
            return ok(id, result);
        }

        // Переход к адресу в открытой IDA — то, ради чего вообще нужен мост.
        std::string cmdGoto(const std::string& id, const std::string& req) {
            unsigned long long ea = getNumber(req, "ea", 0);
            if (ea == 0)
                return fail(id, "ea не задан");
            if (!is_loaded(static_cast<ea_t>(ea)))
                return fail(id, "адрес не загружен в базу");
            jumpto(static_cast<ea_t>(ea));
            return ok(id, "{}");
        }

        std::string cmdSegments(const std::string& id) {
            std::string out = "[";
            int n = get_segm_qty();
            for (int i = 0; i < n; ++i) {
                segment_t* s = getnseg(i);
                if (!s)
                    continue;
                qstring name;
                get_segm_name(&name, s);
                if (i > 0)
                    out += ",";
                out += "{\"name\":" + str(std::string(name.c_str())) +
                       ",\"start\":" + num(s->start_ea) +
                       ",\"end\":" + num(s->end_ea) +
                       ",\"perm\":" + num(s->perm) + "}";
            }
            out += "]";
            return ok(id, "{\"segments\":" + out + "}");
        }

    } // namespace

    std::string handle(const std::string& request) {
        // id может быть и числом, и строкой: getString на числе вернул бы
        // мусор вроде соседнего ключа. Берём сырой токен как есть.
        std::string id = getRawScalar(request, "id");
        if (id.empty())
            id = "0";

        std::string cmd = getString(request, "cmd");
        if (cmd.empty())
            return fail(id, "cmd не задан");

        if (cmd == "ping") return cmdPing(id);
        if (cmd == "list_functions") return cmdListFunctions(id, request);
        if (cmd == "read_bytes") return cmdReadBytes(id, request);
        if (cmd == "goto") return cmdGoto(id, request);
        if (cmd == "segments") return cmdSegments(id);

        return fail(id, "неизвестная команда: " + cmd);
    }

} // namespace commands
