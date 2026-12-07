# core — вся логика без UI и без IDA.
# Правило зависимостей: analyzer -> core <- ui. Здесь ничего не должно знать
# ни про ImGui, ни про IDA, ни про Steam.

add_library(core STATIC
    src/config.cpp
    src/codec.cpp
    src/pool.cpp
    src/sha256.cpp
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

# zstd опционален. Без него пул работает, но без сжатия — это проверяется
# тестом. Подключение: -DCS2_USE_ZSTD=ON и путь в CS2_ZSTD_DIR
# (там должны быть zstd.h и собранная библиотека).
option(CS2_USE_ZSTD "Сжатие пула через zstd" OFF)
if(CS2_USE_ZSTD)
    find_path(ZSTD_INCLUDE_DIR zstd.h HINTS ${CS2_ZSTD_DIR})
    find_library(ZSTD_LIBRARY NAMES zstd HINTS ${CS2_ZSTD_DIR})
    if(NOT ZSTD_INCLUDE_DIR OR NOT ZSTD_LIBRARY)
        message(FATAL_ERROR "CS2_USE_ZSTD=ON, но zstd не найден (CS2_ZSTD_DIR)")
    endif()
    target_include_directories(core PRIVATE ${ZSTD_INCLUDE_DIR})
    target_link_libraries(core PRIVATE ${ZSTD_LIBRARY})
    target_compile_definitions(core PRIVATE CS2_USE_ZSTD)
endif()
