#include <core/pool.h>
#include <core/sha256.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool cond, const std::string& what) {
    std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n";
    if (!cond)
        ++g_failures;
}

static fs::path freshDir(const std::string& name) {
    fs::path p = fs::temp_directory_path() / ("cs2_pool_test_" + name);
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p, ec);
    return p;
}

static void writeFile(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
}

static std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Данные, похожие на .i64: сжимаемые, но не тривиальные.
static std::string makeBlob(std::size_t size, unsigned seed) {
    std::mt19937 rng(seed);
    std::string s;
    s.reserve(size);
    while (s.size() < size) {
        uint32_t v = rng();
        for (int i = 0; i < 8; ++i)
            s.push_back(static_cast<char>('A' + ((v >> (i * 4)) & 0xF)));
    }
    s.resize(size);
    return s;
}

static void testHashVectors() {
    std::cout << "SHA-256, эталонные векторы\n";
    check(core::sha256Hex("", 0) ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "пустая строка");
    check(core::sha256Hex("abc", 3) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "\"abc\"");
}

static void testPutGet() {
    std::cout << "put/get, без сжатия\n";
    fs::path root = freshDir("putget");
    fs::path src = root / "src" / "client.i64";
    std::string data = makeBlob(300 * 1024, 1);
    writeFile(src, data);

    core::Pool pool(root / "pool", root / "hot");
    std::string err;
    check(pool.init(&err), "init" + (err.empty() ? "" : ": " + err));

    auto sha = pool.put(src, core::ObjectKind::IdaDatabase, "client.i64", "1.42.0.1",
                        core::CodecKind::None, 1, &err);
    check(sha.has_value(), "put вернул хеш" + (err.empty() ? "" : ": " + err));
    check(sha && *sha == core::Pool::hashFile(src), "хеш совпадает с посчитанным отдельно");
    check(pool.contains(*sha), "contains");

    fs::path dst = root / "out" / "client.i64";
    check(pool.get(*sha, dst, &err), "get" + (err.empty() ? "" : ": " + err));
    check(readFile(dst) == data, "содержимое совпало побайтово");

    auto info = pool.info(*sha);
    check(info && info->kind == core::ObjectKind::IdaDatabase, "kind сохранён");
    check(info && info->label == "client.i64", "label сохранён");
    check(info && info->buildId == "1.42.0.1", "buildId сохранён");
    check(info && info->rawSize == data.size(), "rawSize верный");
}

static void testDedup() {
    std::cout << "дедуп по содержимому\n";
    fs::path root = freshDir("dedup");
    std::string data = makeBlob(100 * 1024, 7);

    fs::path a = root / "a.i64";
    fs::path b = root / "b.i64";
    writeFile(a, data);
    writeFile(b, data); // тот же файл под другим именем и в другом билде

    core::Pool pool(root / "pool", root / "hot");
    check(pool.init(), "init");

    auto sa = pool.put(a, core::ObjectKind::IdaDatabase, "materialsystem2.i64", "build-a",
                       core::CodecKind::None, 1);
    auto sb = pool.put(b, core::ObjectKind::IdaDatabase, "materialsystem2.i64", "build-b",
                       core::CodecKind::None, 1);

    check(sa && sb && *sa == *sb, "одинаковое содержимое -> один хеш");
    check(pool.list().size() == 1, "в индексе один объект, а не два");
    check(pool.stats().totalStored == data.size(), "на диске один экземпляр");
}

static void testDifferentContent() {
    std::cout << "разное содержимое -> разные объекты\n";
    fs::path root = freshDir("diff");
    fs::path a = root / "a.i64";
    fs::path b = root / "b.i64";
    writeFile(a, makeBlob(50 * 1024, 10));
    writeFile(b, makeBlob(50 * 1024, 11));

    core::Pool pool(root / "pool", root / "hot");
    pool.init();
    auto sa = pool.put(a, core::ObjectKind::IdaDatabase, "soundsystem.i64", "1", core::CodecKind::None, 1);
    auto sb = pool.put(b, core::ObjectKind::IdaDatabase, "soundsystem.i64", "2", core::CodecKind::None, 1);

    check(sa && sb && *sa != *sb, "разные хеши");
    check(pool.list().size() == 2, "два объекта");

    auto byBuild = pool.listBuild("2");
    check(byBuild.size() == 1 && byBuild[0].sha256 == *sb, "listBuild находит нужный");
}

static void testIndexPersist() {
    std::cout << "индекс переживает перезапуск\n";
    fs::path root = freshDir("persist");
    fs::path src = root / "m.i64";
    writeFile(src, makeBlob(20 * 1024, 3));

    std::string sha;
    {
        core::Pool pool(root / "pool", root / "hot");
        pool.init();
        auto s = pool.put(src, core::ObjectKind::IdaDatabase, "materialsystem2.i64", "1.41.9.3",
                          core::CodecKind::None, 1);
        sha = *s;
    }

    core::Pool reopened(root / "pool", root / "hot");
    check(reopened.init(), "повторный init");
    check(reopened.list().size() == 1, "объект на месте после перезапуска");
    auto info = reopened.info(sha);
    check(info && info->buildId == "1.41.9.3", "метаданные сохранились");

    fs::path dst = root / "out.i64";
    check(reopened.get(sha, dst), "get после перезапуска");
    check(readFile(dst) == readFile(src), "содержимое верное");
}

static void testMissingObject() {
    std::cout << "ошибки\n";
    fs::path root = freshDir("errors");
    core::Pool pool(root / "pool", root / "hot");
    pool.init();

    std::string err;
    check(!pool.put(root / "nope.i64", core::ObjectKind::Other, "", "", core::CodecKind::None, 1, &err).has_value(),
          "put несуществующего файла -> nullopt");
    check(!err.empty(), "и есть текст ошибки");

    err.clear();
    check(!pool.get("0000000000000000000000000000000000000000000000000000000000000000",
                    root / "x", &err),
          "get неизвестного хеша -> false");
    check(!err.empty(), "и текст ошибки");

    fs::path empty = root / "empty.bin";
    writeFile(empty, "");
    err.clear();
    check(!pool.put(empty, core::ObjectKind::Other, "", "", core::CodecKind::None, 1, &err).has_value(),
          "пустой файл отклоняется");
}

static void testEvictByBuildCount() {
    std::cout << "вытеснение по числу билдов\n";
    fs::path root = freshDir("evict");
    core::Pool pool(root / "pool", root / "hot");
    pool.init();

    std::vector<std::string> shas;
    for (int b = 0; b < 5; ++b) {
        fs::path src = root / ("f" + std::to_string(b) + ".i64");
        writeFile(src, makeBlob(40 * 1024, static_cast<unsigned>(100 + b)));
        auto s = pool.put(src, core::ObjectKind::IdaDatabase, "client.i64",
                          "build-" + std::to_string(b), core::CodecKind::None, 1);
        shas.push_back(*s);

        // Распаковываем в горячий кэш — иначе вытеснять нечего.
        fs::path dst = root / "tmp.out";
        pool.get(*s, dst);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    check(pool.stats().hotCount == 5, "в горячем кэше 5 объектов");

    pool.evictHot(100ull * 1024 * 1024 * 1024, 2); // лимит огромный, но билдов держим 2

    auto st = pool.stats();
    check(st.hotCount == 2, "осталось 2 объекта (по числу билдов), а было 5");
    check(st.objectCount == 5, "в пуле при этом всё цело — удаляется только распакованное");

    // Два свежих билда должны остаться
    check(fs::exists(pool.hotPath(*pool.info(shas[4]))), "самый свежий билд остался");
    check(fs::exists(pool.hotPath(*pool.info(shas[3]))), "предыдущий остался");
}

static void testHotCacheReuse() {
    std::cout << "горячий кэш не распаковывает повторно\n";
    fs::path root = freshDir("hotreuse");
    fs::path src = root / "m.i64";
    writeFile(src, makeBlob(200 * 1024, 55));

    core::Pool pool(root / "pool", root / "hot");
    pool.init();
    auto sha = pool.put(src, core::ObjectKind::IdaDatabase, "client.i64", "b1",
                        core::CodecKind::None, 1);

    fs::path d1 = root / "1" / "client.i64";
    check(pool.get(*sha, d1), "первое открытие");

    auto hp = pool.hotPath(*pool.info(*sha));
    check(fs::exists(hp), "объект попал в горячий кэш");

    auto mtime1 = fs::last_write_time(hp);

    fs::path d2 = root / "2" / "client.i64";
    check(pool.get(*sha, d2), "второе открытие");
    check(fs::last_write_time(hp) == mtime1, "файл кэша не перезаписывался");
    check(readFile(d2) == readFile(src), "содержимое верное");
}

static void testRemove() {
    std::cout << "удаление\n";
    fs::path root = freshDir("remove");
    fs::path src = root / "m.i64";
    writeFile(src, makeBlob(10 * 1024, 9));

    core::Pool pool(root / "pool", root / "hot");
    pool.init();
    auto sha = pool.put(src, core::ObjectKind::Other, "x", "b", core::CodecKind::None, 1);

    check(pool.remove(*sha), "remove вернул true");
    check(!pool.contains(*sha), "объекта больше нет");
    check(!fs::exists(pool.objectPath(*sha)), "файл удалён с диска");
    check(pool.list().empty(), "индекс пуст");
}

static void testCodecFallback() {
    std::cout << "запрос zstd без собранной поддержки\n";
    fs::path root = freshDir("codec");
    fs::path src = root / "m.i64";
    std::string data = makeBlob(30 * 1024, 21);
    writeFile(src, data);

    core::Pool pool(root / "pool", root / "hot");
    pool.init();

    std::string err;
    auto sha = pool.put(src, core::ObjectKind::Other, "m.i64", "b", core::CodecKind::Zstd, 19, &err);
    check(sha.has_value(), "put не падает, если zstd недоступен");

    auto info = pool.info(*sha);
    if (!core::codecAvailable(core::CodecKind::Zstd)) {
        check(info && info->codec == core::CodecKind::None, "молча откатились к без сжатия");
    }

    fs::path dst = root / "out.bin";
    check(pool.get(*sha, dst), "данные читаются обратно");
    check(readFile(dst) == data, "содержимое верное даже при откате кодека");
}

int main() {
    testHashVectors();
    testPutGet();
    testDedup();
    testDifferentContent();
    testIndexPersist();
    testMissingObject();
    testEvictByBuildCount();
    testHotCacheReuse();
    testRemove();
    testCodecFallback();

    std::cout << "\n" << (g_failures == 0 ? "ВСЕ ТЕСТЫ ПРОШЛИ" : "ПРОВАЛОВ: " + std::to_string(g_failures))
              << "\n";
    return g_failures == 0 ? 0 : 1;
}
