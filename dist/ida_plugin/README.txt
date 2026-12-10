cs2_bridge_9.dll — плагин-мост для IDA 9.x
=========================================

Собран под IDA 9.3.1 SDK, x86-64, PE32+.
Экспортирует только PLUGIN. Импортирует ida.dll и WS2_32.dll.

УСТАНОВКА
---------
1. Программа сама кладёт .dll в свою папку и запускает IDA так,
   чтобы та увидела плагин. Профиль пользователя (%APPDATA%\Hex-Rays)
   не трогается.

   Для ручной проверки плагин можно подсунуть одноразово, не копируя
   в чужие папки — запустить IDA из консоли, подставив свой профиль:

       set IDAUSR=D:\cs2-utils\ida_user
       set CS2_BRIDGE_PORT_FILE=D:\cs2-utils\temp\bridge.port
       "C:\Program Files\IDA 9.3\ida64.exe"

2. Запустить IDA, открыть любой .dll.
3. В Output window должно появиться:

       [cs2_bridge] listening on 127.0.0.1:53412
       (port file: D:\cs2-utils\temp\bridge.port)

   Файл с номером порта пишется по пути из CS2_BRIDGE_PORT_FILE.
   Этот путь задаёт наша программа — плагин сам ничего не выбирает
   и никаких папок не создаёт.

   Если переменной нет (IDA открыта вручную) — файл не создаётся,
   номер порта виден только в Output window. Это нормальный режим.

ПРОВЕРКА
--------
PowerShell:

    # если IDA запущена нашей программой — путь в CS2_BRIDGE_PORT_FILE,
    # если вручную — номер взять из строки "listening on ...:ПОРТ" в Output
    $port = Get-Content "D:\cs2-utils\temp\bridge.port"
    $c = New-Object Net.Sockets.TcpClient("127.0.0.1", [int]$port)
    $s = $c.GetStream()
    $w = New-Object IO.StreamWriter($s); $w.AutoFlush = $true
    $r = New-Object IO.StreamReader($s)
    $w.WriteLine('{"id":1,"cmd":"ping"}')
    $r.ReadLine()

Ожидаемый ответ (id возвращается тем же, чем пришёл — и числом, и строкой):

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
