# cs2-utils v2 — архитектура и структура Solution

Черновик проектных решений, к которым мы пришли в обсуждении. Файл нужен как «единый источник правды»:
каждое решение здесь можно оспорить и переписать, но пока оно не записано — оно забывается через неделю.

---

## 1. Зафиксированные решения

| Область | Решение | Почему так |
|---|---|---|
| UI | Dear ImGui + GLFW + DirectX 11 | Таблицы на десятки тысяч строк рисуются без фризов (`ImGuiListClipper`), нет тяжёлого деплоя Qt |
| Хранение метаданных | Git-репозиторий с нормализованными JSON | Дельта-сжатие, история, `git diff`/`git log -S` бесплатно |
| Сравнение билдов | **семантический** дифф по распарсенным структурам | Текстовый diff ломается от смены порядка элементов |
| Сравнение «что вообще изменилось» | `git diff --name-status tagA tagB` как быстрый фильтр | Отсекает неизменённые библиотеки за миллисекунды |
| Готовые базы `.i64` | пул по SHA-256, сжатие lzma, **без дедупа** | Дедуп замерен и не работает (1.0x); сжатия хватает |
| Доступ к старым билдам | горячий LRU-кэш (NVMe) + холодный пул + сборка on-demand | Требование «открыть за секунду» выполняется для свежих билдов |
| IDA Pro | **не входит** в дистрибутив, только путь в конфиге | Лицензия Hex-Rays, 1.5–3 ГБ, у пользователя уже настроена своя |
| Интеграция с IDA | **свой нативный плагин, обязателен**, сборки под 8.x и 9.x | Нужен двусторонний канал (goto из UI в открытую IDA), `-S` так не умеет |
| Плагин → Python | **не встраивает**, общается с программой по TCP + JSON на 127.0.0.1 | Уходим от разных версий Python в 8.x/9.x |
| Steam | DepotDownloader-подобный sidecar на SteamKit2, `PublishAot` | В C++ нормальной библиотеки нет; нужен выбор отдельных `.dll`, `steamcmd` так не умеет |
| Хранение `.i64` | сжатие lzma/zstd, **без дедупа**, по модулям | Замер: дедуп .i64 даёт 1.0x, см. `i64-probe-results.md` |
| Git-бэкенд | `git.exe` (MinGit) через `CreateProcess` в v2, libgit2 — позже | libgit2 тащит OpenSSL/zlib и капризна в MSVC-сборке |

---

## 2. Структура Solution

```
cs2-utils.sln
├── projects/core        (static lib, C++23)        ← вся логика, без UI и без IDA
├── projects/analyzer    (exe, v1)                  ← ядро анализа, уже есть
├── projects/ui          (exe, ImGui)               ← визуализация: диффы, история, «Открыть в IDA»
└── third_party/
    ├── imgui/  glfw/
    ├── nlohmann_json/  (или simdjson для больших дампов)
    ├── zydis/          (нормализация инструкций, этап 2)
    └── zstd/
bin/                     ← DepotDownloader.exe, git.exe (MinGit) — не в Git, качается setup-скриптом
```

Правило зависимостей — строго в одну сторону:

```
analyzer ─┐
          ├─> core ─> third_party
ui ───────┘
```

`core` **не знает** ни про ImGui, ни про IDA. Это критично: именно поэтому ядро можно тестировать без
установленной игры и переиспользовать в CLI/CI, а на собеседовании это выглядит как зрелая архитектура,
а не как «всё в main.cpp».

### Модули `core`

| Модуль | Ответственность | Ключевой интерфейс |
|---|---|---|
| `snapshot` | загрузка/нормализация/сортировка дампов, запись в рабочую папку | `SnapshotSet load(dir)`, `void write(dir, const SnapshotSet&)` |
| `diff` | семантический дифф двух `SnapshotSet` | `DiffResult diff(const SnapshotSet& a, const SnapshotSet& b)` |
| `vcs` | коммиты, теги, чтение файлов из коммита, `name-status` | `IVcs { commit, tag, listTags, showFile, changedFiles }` |
| `pool` | `.i64`/`.dll` по SHA-256, zstd, LRU-вытеснение | `IPool { get(hash), put(hash, path), touch(hash), evictTo(limit) }` |
| `ida` | поиск установки, сборка командной строки, запуск, ожидание | `IIdaHost { locate(), openBuild(build, snapshot), applySnapshot(...) }` |
| `config` | `config.json`, пути, лимиты кэша | `Config loadOrCreate()` |

`IIdaHost`, `IVcs`, `IPool` — абстракции, чтобы UI не знал реализации и чтобы в тестах подставлялись моки
(тест диффа не должен запускать IDA).

---

## 3. `config.json`

```json
{
  "game": {
    "steamAppId": 730,
    "installDir": "D:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive"
  },
  "ida": {
    "installDir": "C:/Program Files/IDA Professional 9.1",
    "preferredPluginBridge": "idapython",
    "extraArgs": ["-p", "metapc"]
  },
  "storage": {
    "repoDir": "D:/cs2-history",
    "poolDir": "D:/cs2-pool",
    "hotCacheDir": "D:/cs2-hot",
    "hotCacheLimitGb": 40,
    "hotCacheKeepBuilds": 8,
    "compressionLevel": 19
  },
  "tools": {
    "depotDownloader": "bin/DepotDownloader.exe",
    "git": "bin/git.exe"
  },
  "libraries": ["client.dll", "schemasystem.dll", "rendersystemdx11.dll", "pulse_system.dll", "..."]
}
```

Замечания:

- `ida.installDir` — единственное место, где проект касается проприетарного софта. Валидация простая:
  ищем `ida64.exe` + `idat64.exe`; если нет — диалог выбора папки в UI.
- Автоопределение: перебор `C:/Program Files/IDA*/`, `C:/Program Files (x86)/IDA*/`,
  `%LOCALAPPDATA%/Programs/IDA*/`, плюс best-effort чтение реестра
  `HKCU\Software\Hex-Rays\IDA Pro` (там бывает последняя открытая папка/версия). Реестр — вспомогательный
  канал, основной путь всегда конфиг: раскладка IDA между 8.x/9.x и Free/Pro менялась.
- `hotCacheLimitGb` — жёсткий лимит: вытеснение по LRU (`lastOpenedAt` в индексе пула), а не «на глаз».

---

## 4. Интеграция с IDA: свой плагин

Плагин обязателен. Python он не встраивает и IDAPython не использует — это нативный C++ мост,
который общается с программой по TCP.

### 4.1. Куда кладём

В `%APPDATA%\Hex-Rays\IDA Pro\plugins` не лезем. На время процесса выставляем `IDAUSR` на нашу
папку-профиль, где лежит только наш `plugins/`:

```cpp
SetEnvironmentVariableW(L"IDAUSR", L"D:/cs2-utils/ida_user");
// D:/cs2-utils/ida_user/plugins/cs2_bridge_9.dll
```

Пользовательская папка остаётся нетронутой. Откат = удалить папку.

### 4.2. Сборка под 8.x и 9.x

Один код, две сборки:

```
cmake -DIDA_SDK=C:/idasdk83  -> cs2_bridge_8.dll
cmake -DIDA_SDK=C:/idasdk90  -> cs2_bridge_9.dll
```

Различия закрываются `#if IDA_SDK_VERSION`. Ниже 8.0 не собираем. Нужную версию выбираем по file
version `ida64.exe`; если определить не удалось — кладём обе (IDE подхватит совпавшую по ABI, вторая
не загрузится с записью в лог).

SDK требует принятия лицензии Hex-Rays, поэтому исходники плагина живут в `contrib/ida_plugin/`
со своим `CMakeLists.txt` и путём из переменной окружения — не тянутся в основную сборку.

### 4.3. Протокол

TCP на `127.0.0.1`, случайный порт (фиксированный подерётся при двух экземплярах IDA), номер
пишется в `%LOCALAPPDATA%/cs2-utils/bridge.port`. Команды JSON-строками:

Файл: `cs2_bridge_8.dll` / `cs2_bridge_9.dll`, кладётся в `IDAUSR/plugins`, сборка одна на две
версии через `#if IDA_SDK_VERSION`.

Протокол — TCP на `127.0.0.1`, случайный порт, номер пишется в
`%LOCALAPPDATA%/cs2-utils/bridge.port`. Команды JSON-строками:

```
{"cmd":"ping"}
{"cmd":"list_functions","filter":"CBaseEntity"}
{"cmd":"read_bytes","ea":"0x1234","len":64}
{"cmd":"apply_names","items":[{"ea":"0x1234","name":"..."}]}
{"cmd":"dump_snapshot","out":"D:/tmp/snap.json"}
{"cmd":"goto","ea":"0x1234"}          // ради этого плагин и нужен
```

Порядок: программа читает порт, подключается, проверяет `ping` (совпадение версии плагина и
программы), дальше работает. IDA открывается обычным образом, прогресс разметки показывается
в нашем UI, а не в логе.

Отдельно отвергнутый вариант (для истории): IDAPython через `idat64.exe -A -S script.py`.
Не подходит — односторонний, каждый запуск новый процесс, и из UI нельзя прыгнуть на функцию
в уже открытой IDA.

---

## 5. Сценарий «Открыть билд X» (главный сценарий, ради него всё)

```
пользователь жмёт «Открыть билд 14170»
  │
  ├─ hot cache hit (buildId в D:/cs2-hot)  ──> ida64.exe <client.i64>            ~1 сек
  │
  ├─ pool hit (SHA-256 из manifest.json)   ──> zstd -d в hot → ida64.exe         3–6 сек (распаковка 400 МБ)
  │
  └─ miss (билд старый, .i64 никогда не собирался)
        ├─ DepotDownloader → манифест билда X → .dll  (~1–3 мин, зависит от сети)
        ├─ idat64.exe -A -S apply_snapshot.py  + snapshot.json из Git      1–3 мин
        ├─ готовый .i64 → pool (zstd) + hot
        └─ ida64.exe                                                          открылось
```

Что показываем в UI, пока идёт miss: не модальный «пожалуйста, подождите», а прогресс по шагам с
кнопкой «отмена» — иначе программа выглядит зависшей.

**Фоновый прогрев:** воркер следит за Steam-манифестом (`DepotDownloader -manifest_only`), при новом
билде сам качает `.dll`, прогоняет `idat64 -A` и кладёт `.i64` в hot. Пользователь садится за работу —
база уже готова.

---

## 6. Слой Git: что и как коммитим

Рабочая папка `repoDir`:

```
repo/
├── .git/
├── manifest.json          # buildid, hashes (sha256 каждой dll), counts — без elapsed_seconds
├── schema/*.json          # только логика: классы, поля, offset — без адресов
├── convars/*.json         # без global_ea / call_ea / renamed, сортировка по name
├── interfaces/*.json      # без global_ea / global_name, сортировка по name
└── rtti/*.json            # без *_ea и comment, лямбды отфильтрованы, объединены дубликаты
```

- Один билд = один коммит + annotated tag с версией игры.
- Файлы перезаписываются (не «папка на билд») → линейная история, дельты маленькие.
- Получить состояние билда: `git show <tag>:schema/client.json`. Из UI это делает `IVcs::showFile`.
- `git gc` / `git repack -adf` раз в N коммитов — иначе packfile растёт и `git log -S` замедляется.
- Репозиторий с историей **не** пушим на публичный GitHub: сотни билдов в одном репо — это сотни МБ и
  лишний повод для вопросов. Публичный репозиторий = код проекта (+ синтетические тестовые дампы).

Нормализация — это функция `core::snapshot::normalize()`, единая для всех пяти типов. Именно она
отвечает за стабильную сортировку и выкидывание «плавающих» полей; в UI и в диффе уже не должно быть
шума.

---

## 7. Семантический дифф

```cpp
enum class ChangeKind { Added, Removed, Moved, TypeChanged, SizeChanged };

struct FieldDiff  { std::string name; ChangeKind kind; uint32_t oldOffset, newOffset; std::string oldType, newType; };
struct ClassDiff  { std::string name; ChangeKind kind; uint32_t oldSize, newSize; std::vector<FieldDiff> fields; };
struct ConvVarDiff{ std::string name; ChangeKind kind; std::string oldDefault, newDefault; };
struct DiffResult { std::vector<ClassDiff> classes; std::vector<ConvVarDiff> convars; /* interfaces, rtti */ };
```

Сравнение — проход по `unordered_map<std::string_view, T>`, ключ = имя. Сложность `O(n)`, для 30–50 тыс.
классов это единицы миллисекунд. Цвета в UI: Added — зелёный, Removed — красный, Moved/SizeChanged —
жёлтый с `0x120 -> 0x128`.

Отдельно полезная фича почти бесплатно: **«кто сломался»** — список полей, у которых изменился offset.
Это ровно то, что ломает чужие SDK после патча.

---

## 8. Путь к v2 (порядок работ)

1. **Каркас Solution**: проекты `core` / `ui`, CMake или vcxproj-шаблоны, `config.json`, логирование. (0.5–1 день)
2. **`core::snapshot`** — чтение дампов v1, нормализация, запись в `repoDir`. Проверяется на уже
   имеющихся JSON без игры. (1–2 дня)
3. **`core::vcs`** на `git.exe` — commit/tag/listTags/showFile/changedFiles. (1 день)
4. **`core::diff`** + консольный вывод `cs2c diff <tagA> <tagB>` — уже рабочий инструмент, ещё без UI. (2 дня)
5. **UI** на ImGui: два Combo билдов, табы Schema/ConVars/Interfaces/RTTI, таблица + фильтр. (3–4 дня)
6. **`core::pool`** + `core::ida` + «Открыть в IDA». (3–4 дня)
7. **Этап 2 (после MVP)**: Zydis-нормализация инструкций, fuzzy-хеши функций, автопоиск
   «отвалившихся» сигнатур и генерация новых паттернов.

До шага 5 проект уже полезен лично: CLI-дифф после каждого патча экономит те самые часы рутины.

---

## 9. Steam-слой

В C++ нормальной библиотеки для скачивания депотов нет. `steamcmd` нативный, но не умеет качать
отдельные файлы — только депот целиком (~30 ГБ на старый билд вместо 300 МБ нужных `.dll`).

Поэтому: sidecar на **SteamKit2** (та же библиотека, на которой построен DepotDownloader),
`PublishAot=true` — один нативный `.exe` без установки рантайма у пользователя. Общение с основной
программой — JSON через stdio / named pipe. Логин и Steam Guard показываются **в нашем UI**,
пароль живёт только в памяти, на диск попадает лишь refresh token Steam (отзывается в настройках).

Порядок, который экономит всё:

1. CS2 установлена локально? → берём `.dll` прямо с диска, Steam не нужен вообще.
2. Нужен старый билд → `-filelist` из манифеста, качаем только выбранные модули.
3. Сессия Steam уже есть (`ssfn`) → пароль не запрашивается.

## 10. Открытые вопросы

- **nlohmann vs simdjson.** Дампы могут быть в сотни МБ. Предложение: simdjson на чтение (zero-copy,
  `unordered_map` по `string_view`), nlohmann — только на запись/тесты.
- **Один репозиторий на все библиотеки или по репозиторию на `.dll`.** Второй вариант даёт более чистую
  историю (`git log schemasystem.json` без шума от rendesystem), но усложняет теги. Пока — один.
- **Дедуп `.i64` между близкими билдами** (content-defined chunking, как в restic). Даст 10–20× экономии,
  но это отдельный большой кусок; в v2 достаточно zstd + LRU.
- **Синтетические тестовые данные** для публичного репо: мини-«дампы» на 20 классов + мок `.dll`,
  чтобы человек без CS2 запустил и увидел дифф. Нужны обязательно.
