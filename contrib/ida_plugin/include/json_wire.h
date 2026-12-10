#pragma once

// Разбор и сборка JSON для протокола моста.
//
// Вынесено из commands.cpp: тут нет ни одного вызова IDA, поэтому файл
// можно собрать и протестировать обычным компилятором на любой ОС.

#include <cstdint>
#include <string>

namespace commands {

    std::string jsonEscape(const std::string& s);
    std::string str(const std::string& s);
    std::string num(unsigned long long v);

    // Строковое поле: "key":"value"
    std::string getString(const std::string& req, const std::string& key);

    // Числовое поле: "key":123
    unsigned long long getNumber(const std::string& req, const std::string& key,
                                 unsigned long long def = 0);

    // Поле в любом виде — число или строка. Нужно для id, который клиент
    // вправе присылать и так, и так.
    std::string getRawScalar(const std::string& req, const std::string& key);

    std::string ok(const std::string& id, const std::string& result);
    std::string fail(const std::string& id, const std::string& message);

} // namespace commands
