#pragma once

// core/config.h — настройки приложения.
//
// v1 хранил их в плоском config.ini (единственный ключ ida_path).
// v2 переходит на JSON: ключей стало много (пути, лимиты, Steam, модули).
// Старый .ini читается один раз при первом запуске и мигрирует.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace core {

    struct IdaConfig {
        // Путь до idat.exe. Основной канал определения IDA — этот ключ.
        std::filesystem::path path;
        // Версия ("8.3", "9.0", "9.3"). Определяется по file version ida64.exe
        // и решает, какой плагин класть в IDAUSR (cs2_bridge_8/9.dll).
        std::string version;
        // Файл, в который плагин пишет номер своего TCP-порта.
        // Пусто -> %LOCALAPPDATA%/cs2-utils/bridge.port
        std::filesystem::path bridge_port_file;
    };

    struct GameConfig {
        std::filesystem::path installDir;
        int appId = 730;
    };

    struct StorageConfig {
        // Пул: <sha256>.zst для баз и <sha256> сырых .dll
        std::filesystem::path poolDir;
        // Горячий кэш распакованных .i64 (последние N билдов)
        std::filesystem::path hotCacheDir;
        std::uint64_t hotCacheLimitGb = 40;
        // Сколько последних билдов держать распакованными, независимо от лимита
        int hotCacheKeepBuilds = 8;
        std::string compression = "lzma"; // "lzma" | "zstd" | "none"
        int compressionLevel = 1;         // lzma: 0..9, zstd: 1..22
        // Глубина истории в днях. 0 = без ограничения
        int maxHistoryDays = 365;
    };

    struct SteamConfig {
        // Никогда не пароль. Только refresh token, который Steam сам выдаёт
        // и который можно отозвать в настройках аккаунта.
        std::optional<std::string> refreshToken;
        std::filesystem::path sessionFile;
        // Скачивать только нужные .dll (-filelist), а не депот целиком.
        bool fileListOnly = true;
    };

    struct UiConfig {
        std::string theme = "dark";
        std::string language = "ru";
    };

    struct Config {
        IdaConfig ida;
        GameConfig game;
        StorageConfig storage;
        SteamConfig steam;
        UiConfig ui;
        // Какие модули анализировать. Пусто -> взять из modules.json рядом с exe.
        std::vector<std::string> modules;

        // Абсолютный путь к config.json, из которого конфиг прочитан.
        std::filesystem::path sourcePath;
    };

    // Значения по умолчанию, чтобы первый запуск не падал на пустом конфиге.
    Config defaults(const std::filesystem::path& appDir);

    // Читает config.json. Если файла нет — возвращает defaults() и признак
    // needsMigration=false. Если рядом лежит config.ini из v1 — подхватывает
    // из него ida_path и ставит needsMigration=true (вызывающий решает,
    // сохранять ли сразу).
    struct LoadResult {
        Config config;
        bool created = false;        // конфига не было, вернулись умолчания
        bool migrated = false;       // данные пришли из v1 config.ini
        bool hadErrors = false;      // JSON битый / часть ключей не прочитана
        std::string error;           // человекочитаемое описание проблемы
    };

    LoadResult load(const std::filesystem::path& appDir);
    LoadResult loadFile(const std::filesystem::path& configPath);

    // Пишет конфиг. Атомарно: во временный файл + rename, иначе при падении
    // посреди записи останется обрезанный JSON и настройки потеряются.
    bool save(const Config& config, std::string* error = nullptr);

    // Ищет устаревший v1-конфиг (data/config.ini) в каталоге приложения.
    std::optional<std::filesystem::path> findLegacyIni(const std::filesystem::path& appDir);

} // namespace core
