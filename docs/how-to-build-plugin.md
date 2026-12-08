# Как собрать плагин cs2_bridge

Плагин — единственная часть, которую нельзя проверить без Windows и IDA.
Собирается прямо в Visual Studio, как остальные проекты. CMake не нужен.

## 1. SDK

С IDA 9.2 SDK открыт, лицензия Hex-Rays не требуется:

**https://github.com/HexRaysSA/ida-sdk/releases**

Для 9.3 берём релиз `v9.3.1-sdk.1` и файл **`ida-sdk-9.3.1-sdk.1-windows.zip`** (11.6 МБ).

В том же релизе лежит `ida-sdk-windows.zip` (4.8 МБ) — это НЕ SDK, а только
runtime-часть (`cfg`, `loaders`, `plugins`, `procs`, `idc`, `makefile`). Заголовков
`ida.hpp` и `ida.lib` в нём нет, собрать плагин не получится.

В архиве три папки: `sdk`, `idapython`, `dbgsrv`. Нужна `sdk`.

```bat
:: распаковать архив в C:\idasdk2  → получится C:\idasdk2\sdk\
dir /s /b C:\idasdk2\sdk\ida.hpp     :: C:\idasdk2\sdk\include\ida.hpp
dir /s /b C:\idasdk2\sdk\ida.lib     :: C:\idasdk2\sdk\lib\x64_win_vc_64\ida.lib
setx IDASDK C:\idasdk2\sdk
```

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

Плагин не копируется в `%APPDATA%\Hex-Rays\IDA Pro\plugins`. Программа
подсовывает свой профиль через `IDAUSR`:

```bat
mkdir D:\cs2-utils\ida_user\plugins
copy bin\Release\plugins\cs2_bridge_9.dll D:\cs2-utils\ida_user\plugins\
```

Дальше IDA запускается с `IDAUSR=D:\cs2-utils\ida_user` — этим занимается
сама программа, вручную ничего делать не надо.

## 4. Проверка

1. Открыть любой `.dll` в IDA.
2. В Output window должно появиться:
   ```
   [cs2_bridge] listening on 127.0.0.1:53412 (port file: C:\Users\...\bridge.port)
   ```
3. Проверить порт:

```bat
type %LOCALAPPDATA%\cs2-utils\bridge.port
```

4. Пнуть мост (PowerShell):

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

## Если не собралось

| Ошибка | Причина |
|---|---|
| `cannot open include file: 'ida.hpp'` | не задан `IDASDK` или не перезапущена Visual Studio |
| `cannot open file 'ida.lib'` | в SDK нет `lib\x64_win_vc_64` — распакован не тот архив |
| `LNK2001: PLUGIN` | не подключён `exports.def` как Module Definition File |
| `PLUGIN` объявлен, но IDA его не видит | собрана x86-версия вместо x64 |
