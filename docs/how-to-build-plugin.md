# Как собрать плагин cs2_bridge

Плагин — единственная часть, которую нельзя проверить без Windows и IDA.
Ниже — последовательность, которая должна сработать с первого раза.

## 1. SDK

С IDA 9.2 SDK открыт. Берём версию под твою IDA:

**https://github.com/HexRaysSA/ida-sdk/releases**

Для 9.3 подойдёт `v9.3.1-sdk.1` — файл `ida-sdk-windows.zip` (около 12 МБ).

```bat
mkdir C:\idasdk
:: распаковать архив так, чтобы получилось C:\idasdk\include, C:\idasdk\lib
setx IDASDK C:\idasdk
```

`setx` — чтобы переменная сохранилась между сессиями. После этого **закрыть и открыть** консоль.

## 2. ida-cmake

Официальная система сборки, кладётся внутрь SDK:

```bat
git clone https://github.com/allthingsida/ida-cmake.git %IDASDK%\ida-cmake
```

## 3. Сборка

```bat
cd contrib\ida_plugin
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Результат: `build\Release\cs2_bridge_9.dll`.

Нужен CMake 3.27+ (https://cmake.org/download/, при установке отметить «Add to PATH»).

## 4. Установка

Плагин не копируется в `%APPDATA%\Hex-Rays\IDA Pro\plugins`. Программа подсовывает
свой профиль через переменную `IDAUSR`:

```bat
mkdir D:\cs2-utils\ida_user\plugins
copy cs2_bridge_9.dll D:\cs2-utils\ida_user\plugins\
set IDAUSR=D:\cs2-utils\ida_user
```

Для ручной проверки можно скопировать в пользовательскую папку плагинов, но потом удалить.

## 5. Проверка

1. Запустить IDA, открыть любой `.dll`.
2. В Output window должно появиться:
   ```
   [cs2_bridge] listening on 127.0.0.1:53412 (port file: C:\Users\...\bridge.port)
   ```
3. Проверить порт:

```bat
type %LOCALAPPDATA%\cs2-utils\bridge.port
```

4. Пни мост (PowerShell):

```powershell
$port = Get-Content "$env:LOCALAPPDATA\cs2-utils\bridge.port"
$c = New-Object Net.Sockets.TcpClient("127.0.0.1", [int]$port)
$s = $c.GetStream(); $w = New-Object IO.StreamWriter($s); $w.AutoFlush = $true
$r = New-Object IO.StreamReader($s)
$w.WriteLine('{"id":1,"cmd":"ping"}')
$r.ReadLine()
```

Ожидаемый ответ:

```json
{"id":1,"ok":true,"result":{"version":"0.1.0","ida":"9.3","input":"...","imagebase":...,"autoanalysis":true}}
```

## Что делать, если не собралось

| Ошибка | Причина |
|---|---|
| `Не задана переменная окружения IDASDK` | не перезапущена консоль после `setx` |
| `find_package(idasdk)` не находит | не склонирован `ida-cmake` в `%IDASDK%\ida-cmake` |
| `ida_add_plugin` неизвестна | CMake старше 3.27 |
| Ошибки в `bridge_server.cpp` | нет `ws2_32` — проверить `target_link_libraries` |

## Известные ограничения

- Плагин собирается под 9.x. Для 8.x SDK в открытом доступе нет — при необходимости
  берётся из установленной IDA 8.x или у Hex-Rays по лицензии.
- Сервер слушает только `127.0.0.1`, наружу не выходит.
- Один клиент за раз: программа — единственный потребитель, а доступ к базе IDA
  всё равно сериализуется через `execute_sync`.
