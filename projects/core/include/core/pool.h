#pragma once

// core/pool.h — хранилище тяжёлых артефактов по SHA-256.
//
// Заменяет v1-схему, где кэш .i64 лежал в temp/cache, а дампы — в
// output/<session>/, то есть в трёх местах без связи между собой.
//
// Схема:
//   <poolDir>/objects/<xx>/<sha256>.zst   сжатый объект
//   <poolDir>/index.json                  метаданные: размер, тип, время, LRU
//
// Объект адресуется хешем содержимого: две одинаковые базы на разных билдах
// дают один файл. Хеш считается от СЫРОГО содержимого, до сжатия, поэтому
// смена кодека не ломает ссылки.
//
// Дедупа по внутренней структуре .i64 здесь нет и не будет: замер
// (docs/i64-probe-results.md) показал, что он даёт 1.0x.

#include <core/codec.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace core {

    enum class ObjectKind { Unknown, IdaDatabase, Dll, Snapshot, Other };

    ObjectKind objectKindFromString(const std::string& s);
    const char* objectKindToString(ObjectKind k);

    struct ObjectInfo {
        std::string sha256;
        ObjectKind kind = ObjectKind::Unknown;
        std::string label;        // напр. "client.i64" — только для читаемости
        std::string buildId;      // к какому билду относится
        std::uint64_t rawSize = 0;
        std::uint64_t storedSize = 0;
        CodecKind codec = CodecKind::None;
        std::int64_t createdAt = 0;   // unix, сек
        std::int64_t lastUsedAt = 0;  // unix, сек — для LRU
    };

    struct PoolStats {
        std::uint64_t totalStored = 0; // на диске
        std::uint64_t totalRaw = 0;    // до сжатия
        std::size_t objectCount = 0;
        std::size_t hotCount = 0;      // распаковано в горячем кэше
        std::uint64_t hotBytes = 0;
    };

    class Pool {
    public:
        Pool(std::filesystem::path poolDir, std::filesystem::path hotDir);

        // Создаёт каталоги при необходимости. false — если не удалось.
        bool init(std::string* error = nullptr);

        // Кладёт файл в пул. Считает хеш по содержимому, сжимает во временный
        // файл и атомарно переименовывает. Если объект с таким хешем уже есть —
        // ничего не делает и возвращает существующий sha.
        std::optional<std::string> put(const std::filesystem::path& source,
                                       ObjectKind kind,
                                       const std::string& label,
                                       const std::string& buildId,
                                       CodecKind codec,
                                       int level,
                                       std::string* error = nullptr);

        // Регистрирует объект, который уже лежит в пуле (например, при
        // импорте старого каталога). Обновляет lastUsedAt.
        bool touch(const std::string& sha256);

        // Достаёт объект в destination. Сначала смотрит горячий кэш, потом пул.
        // Обновляет lastUsedAt.
        bool get(const std::string& sha256,
                 const std::filesystem::path& destination,
                 std::string* error = nullptr);

        // Есть ли объект в пуле или горячем кэше.
        bool contains(const std::string& sha256) const;

        std::optional<ObjectInfo> info(const std::string& sha256) const;
        std::vector<ObjectInfo> list() const;
        std::vector<ObjectInfo> listBuild(const std::string& buildId) const;

        // Все объекты указанного билда. Используется для "открыть билд X".
        // Горячий кэш вытесняется по LRU, если превышен лимит ИЛИ количество
        // билдов больше hotCacheKeepBuilds — что наступит раньше.
        void evictHot(std::uint64_t hotLimitBytes, int keepBuilds);

        // Путь объекта в пуле (не гарантирует существование).
        std::filesystem::path objectPath(const std::string& sha256) const;

        // Путь в горячем кэше. Распакованные объекты именуются
        // <sha256>__<label>, чтобы в Проводнике было понятно, что это.
        std::filesystem::path hotPath(const ObjectInfo& info) const;

        PoolStats stats() const;

        // Удаляет объект из пула и горячего кэша.
        bool remove(const std::string& sha256);

        const std::filesystem::path& poolDir() const { return poolDir_; }
        const std::filesystem::path& hotDir() const { return hotDir_; }

        // SHA-256 файла, hex в нижнем регистре.
        static std::string hashFile(const std::filesystem::path& p, std::string* error = nullptr);

    private:
        bool loadIndex(std::string* error);
        bool saveIndex(std::string* error) const;

        std::filesystem::path poolDir_;
        std::filesystem::path hotDir_;
        std::vector<ObjectInfo> objects_;
        bool dirty_ = false;
    };

} // namespace core
