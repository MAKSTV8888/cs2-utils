// Команды моста.
//
// Пока реализованы только те, которых нет в DumpSource2 с GitHub: работа
// с базой IDA. Конвары, схемы, интерфейсы берутся из репозитория
// SteamTracking/GameTracking-CS2 и здесь не дублируются.

#include <commands.h>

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

        // --- минимальный JSON ---
        // Полноценный парсер здесь не нужен: запросы короткие и заранее
        // известной формы. Но экранирование строк обязательно, иначе имена
        // функций с кавычками сломают ответ.

        std::string jsonEscape(const std::string& s) {
            std::string out;
            out.reserve(s.size() + 8);
            for (unsigned char c : s) {
                switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        qsnprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    }
                    else {
                        out.push_back(static_cast<char>(c));
                    }
                }
            }
            return out;
        }

        std::string str(const std::string& s) {
            return "\"" + jsonEscape(s) + "\"";
        }

        std::string num(unsigned long long v) {
            return std::to_string(v);
        }

        // Ищет значение строкового поля в запросе. Не парсер, а поиск
        // подстроки "key":"value" — достаточно для нашего протокола.
        std::string getString(const std::string& req, const std::string& key) {
            std::string pat = "\"" + key + "\"";
            size_t k = req.find(pat);
            if (k == std::string::npos)
                return {};
            size_t colon = req.find(':', k + pat.size());
            if (colon == std::string::npos)
                return {};
            size_t q1 = req.find('"', colon);
            if (q1 == std::string::npos)
                return {};
            size_t q2 = req.find('"', q1 + 1);
            if (q2 == std::string::npos)
                return {};
            return req.substr(q1 + 1, q2 - q1 - 1);
        }

        unsigned long long getNumber(const std::string& req, const std::string& key,
                                     unsigned long long def = 0) {
            std::string pat = "\"" + key + "\"";
            size_t k = req.find(pat);
            if (k == std::string::npos)
                return def;
            size_t colon = req.find(':', k + pat.size());
            if (colon == std::string::npos)
                return def;
            size_t i = colon + 1;
            while (i < req.size() && (req[i] == ' ' || req[i] == '\t'))
                ++i;
            unsigned long long v = 0;
            bool any = false;
            while (i < req.size() && req[i] >= '0' && req[i] <= '9') {
                v = v * 10 + static_cast<unsigned>(req[i] - '0');
                any = true;
                ++i;
            }
            return any ? v : def;
        }

        std::string ok(const std::string& id, const std::string& result) {
            return "{\"id\":" + id + ",\"ok\":true,\"result\":" + result + "}";
        }

        std::string fail(const std::string& id, const std::string& message) {
            return "{\"id\":" + id + ",\"ok\":false,\"error\":" + str(message) + "}";
        }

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
        std::string id = getString(request, "id");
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
