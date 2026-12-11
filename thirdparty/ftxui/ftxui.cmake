# Сборка FTXUI 7.0.3 без их CMake-инфраструктуры.
# Список исходников = цели screen/dom/component из официального CMakeLists.txt.
# loop.cpp исключён: не входит в сборку и дублирует символы из app.cpp.

file(GLOB FTXUI_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/src/ftxui/util/*.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/ftxui/screen/*.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/ftxui/dom/*.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/src/ftxui/component/*.cpp")

list(FILTER FTXUI_SOURCES EXCLUDE REGEX "_test\\.cpp$")
list(FILTER FTXUI_SOURCES EXCLUDE REGEX "fuzzer")
list(FILTER FTXUI_SOURCES EXCLUDE REGEX "benchmark")

add_library(ftxui-static STATIC ${FTXUI_SOURCES})
target_include_directories(ftxui-static PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/src")
target_compile_features(ftxui-static PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(ftxui-static PRIVATE /utf-8)
endif()
