cmake_minimum_required(VERSION 3.27)
project(cs2_bridge)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ida-cmake ставится внутрь SDK: git clone https://github.com/allthingsida/ida-cmake.git %IDASDK%\ida-cmake
# Путь к SDK берётся из переменной окружения IDASDK — в репозиторий его не кладём.
if(NOT DEFINED ENV{IDASDK} OR "$ENV{IDASDK}" STREQUAL "")
    message(FATAL_ERROR "Не задана переменная окружения IDASDK (путь к IDA SDK 9.2+)")
endif()

include($ENV{IDASDK}/ida-cmake/bootstrap.cmake)
find_package(idasdk REQUIRED)

# Одна и та же сборка работает под 9.x. Для 8.x SDK нет в открытом доступе,
# поэтому поддержку 8.x отложили: имя файла всё равно различается, чтобы
# не перепутать при копировании в IDAUSR.
set(PLUGIN_NAME cs2_bridge_9)

ida_add_plugin(${PLUGIN_NAME}
    SOURCES
        src/plugin.cpp
        src/bridge_server.cpp
        src/commands.cpp
    INCLUDE_DIRECTORIES
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(${PLUGIN_NAME} PRIVATE
    CS2_BRIDGE_VERSION="0.1.0"
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(${PLUGIN_NAME} PRIVATE /W4 /permissive- /utf-8)
endif()

# Winsock нужен для TCP-сервера моста.
target_link_libraries(${PLUGIN_NAME} PRIVATE ws2_32)
