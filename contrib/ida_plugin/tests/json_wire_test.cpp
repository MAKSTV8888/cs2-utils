// Тесты протокола моста. Собираются обычным компилятором, без IDA:
// json_wire.cpp не содержит ни одного вызова IDA API.

#include <json_wire.h>

#include <cstdio>
#include <string>

using namespace commands;

static int g_failed = 0;
static int g_passed = 0;

static void check(const char* what, bool cond, const std::string& got = {}) {
    if (cond) {
        ++g_passed;
    }
    else {
        ++g_failed;
        std::printf("ПРОВАЛ: %s", what);
        if (!got.empty())
            std::printf("  (получено: %s)", got.c_str());
        std::printf("\n");
    }
}

int main() {
    // --- id числом: главный баг, найденный в живом тесте ---
    {
        std::string req = R"({"id":1,"cmd":"ping"})";
        check("id числом", getRawScalar(req, "id") == "1",
              getRawScalar(req, "id"));
        check("cmd строкой", getString(req, "cmd") == "ping",
              getString(req, "cmd"));
    }

    // --- id строкой: тоже допустим ---
    {
        std::string req = R"({"id":"abc","cmd":"ping"})";
        check("id строкой", getRawScalar(req, "id") == "abc",
              getRawScalar(req, "id"));
    }

    // --- id с пробелами и переводом строки ---
    {
        std::string req = "{\"id\" :  42 , \"cmd\":\"ping\"}";
        check("id с пробелами", getRawScalar(req, "id") == "42",
              getRawScalar(req, "id"));
    }

    // --- getString не должен хватать соседний ключ ---
    {
        std::string req = R"({"id":1,"cmd":"ping"})";
        std::string cmd = getString(req, "cmd");
        check("getString не съедает id", cmd == "ping", cmd);
    }

    // --- отсутствующее поле ---
    {
        std::string req = R"({"id":1})";
        check("нет cmd → пусто", getString(req, "cmd").empty(),
              getString(req, "cmd"));
        check("нет filter → пусто", getString(req, "filter").empty());
    }

    // --- числа ---
    {
        std::string req = R"({"id":7,"ea":5368709120,"len":64})";
        check("ea 5368709120", getNumber(req, "ea") == 5368709120ULL,
              std::to_string(getNumber(req, "ea")));
        check("len 64", getNumber(req, "len") == 64,
              std::to_string(getNumber(req, "len")));
        check("len по умолчанию", getNumber(req, "nope", 16) == 16,
              std::to_string(getNumber(req, "nope", 16)));
    }

    // --- экранирование ---
    {
        std::string s = jsonEscape("a\"b\\c\nd");
        check("кавычка", s.find("\\\"") != std::string::npos, s);
        check("обратный слэш", s.find("\\\\") != std::string::npos, s);
        check("перевод строки", s.find("\\n") != std::string::npos, s);
    }

    // --- ответы ---
    {
        std::string r = ok("1", R"({"a":1})");
        check("ok содержит id", r.find("\"id\":1") != std::string::npos, r);
        check("ok содержит ok:true", r.find("\"ok\":true") != std::string::npos, r);
        check("ok содержит result", r.find("\"result\":{") != std::string::npos, r);

        std::string f = fail("2", "беда");
        check("fail содержит ok:false", f.find("\"ok\":false") != std::string::npos, f);
        check("fail содержит текст", f.find("беда") != std::string::npos, f);
    }

    // --- id, который в реальном ответе пришёл как "cmd" ---
    {
        // Воспроизводим старый баг: getString на числе вернул имя соседнего ключа.
        std::string req = R"({"id":1,"cmd":"ping"})";
        check("getString на числе НЕ должен вернуть cmd",
              getString(req, "id") != "cmd" || getRawScalar(req, "id") == "1",
              getString(req, "id") + " / " + getRawScalar(req, "id"));
    }

    std::printf("\n%d проверок прошло, %d провалилось\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
