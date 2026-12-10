// Реализация разбора/сборки JSON для протокола моста.
// Ни одного вызова IDA — компилируется и тестируется где угодно.

#include <json_wire.h>

#include <cstdio>

namespace commands {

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
                snprintf(buf, sizeof(buf), "\\u%04x", c);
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
                             unsigned long long def) {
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

// Возвращает значение поля как есть: и для 1, и для "abc".
// Нужно для полей, которые протокол допускает в обоих видах.
std::string getRawScalar(const std::string& req, const std::string& key) {
    std::string pat = "\"" + key + "\"";
    size_t k = req.find(pat);
    if (k == std::string::npos)
        return {};
    size_t colon = req.find(':', k + pat.size());
    if (colon == std::string::npos)
        return {};

    size_t i = colon + 1;
    while (i < req.size() && (req[i] == ' ' || req[i] == '\t' || req[i] == '\n'))
        ++i;
    if (i >= req.size())
        return {};

    if (req[i] == '"') {
        size_t q2 = req.find('"', i + 1);
        if (q2 == std::string::npos)
            return {};
        return req.substr(i + 1, q2 - i - 1);
    }

    // Число или true/false — до запятой или закрывающей скобки.
    size_t e = i;
    while (e < req.size() && req[e] != ',' && req[e] != '}' && req[e] != ']')
        ++e;
    std::string v = req.substr(i, e - i);
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r'))
        v.pop_back();
    return v;
}

std::string ok(const std::string& id, const std::string& result) {
    return "{\"id\":" + id + ",\"ok\":true,\"result\":" + result + "}";
}

std::string fail(const std::string& id, const std::string& message) {
    return "{\"id\":" + id + ",\"ok\":false,\"error\":" + str(message) + "}";
}


} // namespace commands
