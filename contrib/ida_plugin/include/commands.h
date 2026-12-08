#pragma once

// Команды моста. Каждая принимает JSON-строку запроса и возвращает JSON-строку
// ответа. Разбор/сборка JSON — минимальные, ровно под наш протокол.

#include <string>

namespace commands {

    // Обрабатывает одну строку запроса. Всегда возвращает валидный JSON.
    std::string handle(const std::string& request);

} // namespace commands
