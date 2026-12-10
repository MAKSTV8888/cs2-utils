# Как собрать плагин cs2_bridge

Готовый `cs2_bridge_9.dll` уже лежит в `dist/ida_plugin/` — собран под IDA 9.3.1,
x86-64. Можно сразу ставить и проверять, ничего не собирая.

Собирать самому нужно, если правишь код. Сборка — в Visual Studio, как остальные
проекты. CMake не нужен.

## 1. SDK

С IDA 9.2 SDK открыт, лицензия Hex-Rays не требуется:

**https://github.com/HexRaysSA/ida-sdk/releases**

**В релизных архивах `include/` и `lib/` нет.** Проверено: и в `ida-sdk-windows.zip`
(4.8 МБ), и в `ida-sdk-9.3.1-sdk.1-windows.zip` (11.6 МБ) лежит только runtime —
`cfg`, `loaders`, `plugins`, `procs`, `idc`, `makefile`. Заголовков `ida.hpp` там
нет вообще.

Полный SDK (с `include/` и `lib/`) лежит только в исходниках репозитория:

```bat
:: скачать архив тега и распаковать
:: https://codeload.github.com/HexRaysSA/ida-sdk/tar.gz/refs/tags/v9.3.1-sdk.1
:: внутри: ida-sdk-9.3.1-sdk.1\src\  ← это и есть IDASDK
```

```bat
dir /s /b C:\idasdk\src\ida.hpp
:: → C:\idasdk\src\include\ida.hpp
dir /s /b C:\idasdk\src\ida.lib
:: → C:\idasdk\src\lib\x64_win_64\ida.lib     (именно x64_win_64, не x64_win_vc_64)

setx IDASDK C:\idasdk\src
```

Имя папки в 9.3 — `x64_win_64`. В более старых SDK было `x64_win_vc_64`;
в `.vcxproj` прописан первый вариант.

`setx` сохраняет переменную между сессиями. После этого **закрыть и заново
открыть Visual Studio** — иначе она не увидит `IDASDK`.

## 2. Сборка

Открыть `cs2-utils.sln`, проект **cs2_bridge**, конфигурация `Release | x64`, F5.

Или из консоли:

```bat
msbuild cs2-utils.sln /p:Configuration=Release /p:Platform=x64 /t:cs2_bridge
```

Результат: `bin\Release\plugins\cs2_bridge_9.dll`.

Опция `PLUGIN` экспортируется через `contrib/ida_plugin/exports.def` — без этого
IDA не увидит плагин.

## 3. Установка

Профиль пользователя (`%APPDATA%\Hex-Rays`) не трогаем. Программа кладёт `.dll`
в свою папку и запускает IDA так, чтобы та нашла плагин.

Для ручной проверки — одноразовый запуск без копирования в чужие папки:

```bat
set IDAUSR=D:\cs2-utils\ida_user
set CS2_BRIDGE_PORT_FILE=D:\cs2-utils\temp\bridge.port
"C:\Program Files\IDA 9.3\ida64.exe"
```

`CS2_BRIDGE_PORT_FILE` — единственный путь, куда плагин пишет файл с номером
порта. Переменную всегда задаёт программа. Если её нет (IDA открыта вручную) —
файл не создаётся вообще, порт виден только в Output window.

Плагин **сам не выбирает путей и не создаёт папок**: ни `%APPDATA%`, ни
`%LOCALAPPDATA%`, ни `%TEMP%`.

## 4. Проверка

1. Открыть любой `.dll` в IDA.
2. В Output window должно появиться:
   ```
   [cs2_bridge] listening on 127.0.0.1:53412 (port file: C:\Users\...\bridge.port)
   ```
3. Проверить порт:

```bat
type D:\cs2-utils\temp\bridge.port
```

4. Пнуть мост (PowerShell):

```powershell
$port = Get-Content "D:\cs2-utils\temp\bridge.port"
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

## Если не собралось

| Ошибка | Причина |
|---|---|
| `cannot open include file: 'ida.hpp'` | не задан `IDASDK` или не перезапущена Visual Studio |
| `cannot open file 'ida.lib'` | в SDK нет `lib\x64_win_vc_64` — распакован не тот архив |
| `LNK2001: PLUGIN` | не подключён `exports.def` как Module Definition File |
| `PLUGIN` объявлен, но IDA его не видит | собрана x86-версия вместо x64 |
