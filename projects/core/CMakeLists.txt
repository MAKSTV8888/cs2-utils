# core — вся логика без UI и без IDA.
# Правило зависимостей: analyzer -> core <- ui. Здесь ничего не должно знать
# ни про ImGui, ни про IDA, ни про Steam.

add_library(core STATIC
    src/config.cpp
)

# nlohmann/json 3.12 — header-only, лежит в thirdparty/nlohmann/json.hpp.
# Путь PRIVATE: наружу заголовки thirdparty не отдаём, пользователи core
# не должны зависеть от деталей парсинга конфига.
target_include_directories(core
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/thirdparty
)

if(MSVC)
    target_compile_definitions(core PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()
