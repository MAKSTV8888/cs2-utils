# FTXUI 7.0.3

Библиотека TUI на C++20. Взята тегом `v7.0.3` с
https://github.com/ArthurSonzogni/FTXUI (MIT, см. LICENSE).

## Почему здесь лежит целиком

Сборка FTXUI рассчитана на их собственный CMake с подпроектами и тестами.
Препарировать не стали — положили `include/` и `src/` как есть, а список
исходников для сборки взяли из их `CMakeLists.txt` (цели `screen`, `dom`,
`component`), исключив тесты, фаззеры и бенчмарки.

Один файл удалён: `src/ftxui/component/loop.cpp`. Он не участвует в
официальной сборке и дублирует символы из `app.cpp` — линковка падала с
`multiple definition`.

## Подключение

CMake:

```cmake
include(thirdparty/ftxui/ftxui.cmake)
target_link_libraries(myapp PRIVATE ftxui-static)
```

Visual Studio: файлы добавлены в `projects/ftxui/ftxui.vcxproj`.
Соберите его один раз — получится `ftxui.lib`, который линкуется к
основному приложению.

Заголовки подключаются как обычно:

```cpp
#include <ftxui/component/component.hpp>
#include <ftxui/dom/elements.hpp>
```
