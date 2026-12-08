cs2_bridge_9.dll — плагин-мост для IDA 9.x
=========================================

Собран под IDA 9.3.1 SDK, x86-64, PE32+.
Экспортирует только PLUGIN. Импортирует ida.dll и WS2_32.dll.

УСТАНОВКА
---------
1. Скопировать cs2_bridge_9.dll в папку плагинов IDA:

       %APPDATA%\Hex-Rays\IDA Pro\plugins\

   (для IDA 9.x путь именно такой; программа подсовывает свой IDAUSR,
    но для ручной проверки проще положить сюда)

2. Запустить IDA, открыть любой .dll.
3. В Output window должно появиться:

       [cs2_bridge] listening on 127.0.0.1:53412
       (port file: C:\Users\<ты>\AppData\Local\cs2-utils\bridge.port)

ПРОВЕРКА
--------
PowerShell:

    $port = Get-Content "$env:LOCALAPPDATA\cs2-utils\bridge.port"
    $c = New-Object Net.Sockets.TcpClient("127.0.0.1", [int]$port)
    $s = $c.GetStream()
    $w = New-Object IO.StreamWriter($s); $w.AutoFlush = $true
    $r = New-Object IO.StreamReader($s)
    $w.WriteLine('{"id":1,"cmd":"ping"}')
    $r.ReadLine()

Ожидаемый ответ:

    {"id":1,"ok":true,"result":{"version":"0.1.0","ida":"9.3...","input":"...",
     "imagebase":...,"autoanalysis":true}}

КОМАНДЫ
-------
{"id":1,"cmd":"ping"}
{"id":2,"cmd":"segments"}
{"id":3,"cmd":"list_functions","filter":"Schema","limit":100}
{"id":4,"cmd":"read_bytes","ea":5368709120,"len":64}
{"id":5,"cmd":"goto","ea":5368709120}

ЧЕГО В ПЛАГИНЕ НЕТ И НЕ БУДЕТ
-----------------------------
Конвары, схемы классов, интерфейсы, netvars — это всё берётся из
SteamTracking/GameTracking-CS2 на GitHub. Дублировать их в плагине
незачем: чужие данные разошлись бы с нашими и только путали.

В плагине только то, чего на GitHub нет:
  - RTTI / vftable и индексы виртуальных функций
  - имена функций и адреса
  - привязка строк к функциям
  - паттерны и их перенос между билдами
