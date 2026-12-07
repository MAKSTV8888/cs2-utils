#include <core/config.h>

#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool cond, const std::string& what) {
    std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n";
    if (!cond)
        ++g_failures;
}

static fs::path tempDir(const std::string& name) {
    fs::path p = fs::temp_directory_path() / ("cs2_core_test_" + name);
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p, ec);
    return p;
}

static void testDefaults() {
    std::cout << "defaults\n";
    fs::path dir = tempDir("defaults");
    core::LoadResult r = core::load(dir);

    check(r.created, "конфига не было -> created");
    check(!r.migrated, "нет legacy ini -> migrated=false");
    check(r.config.storage.poolDir == dir / "pool", "poolDir по умолчанию рядом с exe");
    check(r.config.storage.hotCacheLimitGb == 40, "лимит горячего кэша 40 ГБ");
    check(r.config.storage.maxHistoryDays == 365, "история год по умолчанию");
    check(r.config.game.appId == 730, "appId CS2");
}

static void testRoundTrip() {
    std::cout << "round-trip\n";
    fs::path dir = tempDir("roundtrip");

    core::LoadResult r = core::load(dir);
    core::Config c = r.config;
    c.ida.path = fs::path("/opt/ida/idat64");
    c.ida.version = "9.3";
    c.game.installDir = fs::path("/games/cs2");
    c.storage.compression = "zstd";
    c.storage.compressionLevel = 19;
    c.storage.hotCacheLimitGb = 120;
    c.steam.refreshToken = "token123";
    c.modules = {"client.dll", "server.dll"};

    std::string err;
    check(core::save(c, &err), "save() без ошибок" + (err.empty() ? "" : ": " + err));

    core::LoadResult r2 = core::load(dir);
    check(!r2.created, "файл найден при повторном чтении");
    check(r2.config.ida.path == fs::path("/opt/ida/idat64"), "ida.path сохранился");
    check(r2.config.ida.version == "9.3", "ida.version сохранился");
    check(r2.config.storage.compression == "zstd", "compression сохранился");
    check(r2.config.storage.compressionLevel == 19, "compressionLevel сохранился");
    check(r2.config.storage.hotCacheLimitGb == 120, "hotCacheLimitGb сохранился");
    check(r2.config.steam.refreshToken && *r2.config.steam.refreshToken == "token123",
          "refreshToken сохранился");
    check(r2.config.modules.size() == 2 && r2.config.modules[0] == "client.dll", "modules сохранились");
    check(!r2.hadErrors, "ошибок чтения нет");
}

static void testLegacyMigration() {
    std::cout << "миграция v1 config.ini\n";
    fs::path dir = tempDir("legacy");
    fs::create_directories(dir / "data");

    {
        std::ofstream f(dir / "data" / "config.ini");
        f << "ida_path=C:\\Program Files\\IDA Professional 9.3\\idat.exe\n";
    }

    check(core::findLegacyIni(dir).has_value(), "legacy ini найден");

    core::LoadResult r = core::load(dir);
    check(r.migrated, "миграция сработала");
    check(r.config.ida.path == fs::path("C:\\Program Files\\IDA Professional 9.3\\idat.exe"),
          "ida_path перенесён из ini");

    // После сохранения ini больше не нужен, но не удаляем — решает вызывающий.
    check(core::save(r.config), "мигрированный конфиг сохраняется");
    core::LoadResult r2 = core::load(dir);
    check(!r2.migrated, "второй запуск уже без миграции");
    check(r2.config.ida.path == r.config.ida.path, "путь не потерялся");
}

static void testLegacyWithoutIdaPath() {
    std::cout << "legacy ini без ida_path\n";
    fs::path dir = tempDir("legacy_empty");
    fs::create_directories(dir / "data");
    {
        std::ofstream f(dir / "data" / "config.ini");
        f << "ida_path=\nfoo=bar\n";
    }
    core::LoadResult r = core::load(dir);
    check(!r.migrated, "пустой ida_path не считается миграцией");
    check(r.config.ida.path.empty(), "path пустой");
}

static void testBrokenJson() {
    std::cout << "битый config.json\n";
    fs::path dir = tempDir("broken");
    {
        std::ofstream f(dir / "config.json");
        f << "{ \"ida\": { \"path\": ";
    }

    core::LoadResult r = core::load(dir);
    check(r.hadErrors, "hadErrors=true");
    check(!r.error.empty(), "есть описание ошибки");
    check(r.config.storage.poolDir == dir / "pool", "вернулись умолчания");
}

static void testPartialJson() {
    std::cout << "неполный config.json\n";
    fs::path dir = tempDir("partial");
    {
        std::ofstream f(dir / "config.json");
        f << R"({ "ida": { "path": "/x/idat" } })";
    }
    core::LoadResult r = core::load(dir);
    check(!r.hadErrors, "неполный, но валидный JSON не считается ошибкой");
    check(r.config.ida.path == fs::path("/x/idat"), "прочитан ida.path");
    check(r.config.storage.hotCacheLimitGb == 40, "остальное из умолчаний");
    check(r.config.game.appId == 730, "appId из умолчаний");
}

static void testAtomicSave() {
    std::cout << "атомарная запись\n";
    fs::path dir = tempDir("atomic");
    core::LoadResult r = core::load(dir);
    core::Config c = r.config;
    c.ida.version = "8.3";

    check(core::save(c), "первое сохранение");
    check(core::save(c), "второе сохранение поверх");
    check(!fs::exists(dir / "config.json.tmp"), "временный файл не остался");
    check(core::load(dir).config.ida.version == "8.3", "значение актуальное");
}

static void testNullRefreshToken() {
    std::cout << "refreshToken = null\n";
    fs::path dir = tempDir("nulltoken");
    core::LoadResult r = core::load(dir);
    core::Config c = r.config;
    c.steam.refreshToken.reset();
    check(core::save(c), "сохранение без токена");

    std::ifstream f(dir / "config.json");
    std::string body((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    check(body.find("\"refreshToken\": null") != std::string::npos, "записан null, а не пустая строка");
    check(!core::load(dir).config.steam.refreshToken.has_value(), "читается обратно как nullopt");
}

int main() {
    testDefaults();
    testRoundTrip();
    testLegacyMigration();
    testLegacyWithoutIdaPath();
    testBrokenJson();
    testPartialJson();
    testAtomicSave();
    testNullRefreshToken();

    std::cout << "\n" << (g_failures == 0 ? "ВСЕ ТЕСТЫ ПРОШЛИ" : "ПРОВАЛОВ: " + std::to_string(g_failures))
              << "\n";
    return g_failures == 0 ? 0 : 1;
}
