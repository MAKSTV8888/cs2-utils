#include <core/pool.h>
#include <core/sha256.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>

namespace fs = std::filesystem;
using nlohmann::json;

namespace core {
    namespace {

        std::int64_t nowSec() {
            return static_cast<std::int64_t>(
                std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch())
                    .count());
        }

        std::uint64_t fileSize(const fs::path& p) {
            std::error_code ec;
            auto s = fs::file_size(p, ec);
            return ec ? 0 : static_cast<std::uint64_t>(s);
        }

        bool copyFileTo(const fs::path& from, const fs::path& to, std::string* error) {
            std::error_code ec;
            fs::create_directories(to.parent_path(), ec);
            fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                if (error)
                    *error = "копирование " + from.string() + " -> " + to.string() + ": " + ec.message();
                return false;
            }
            return true;
        }

        // Имя файла в горячем кэше: <sha256 первые 8>__<label>.
        // Полный хеш в имени не нужен, но первые символы помогают глазами
        // отличить версии, а label делает каталог читаемым.
        std::string hotFileName(const ObjectInfo& info) {
            std::string label = info.label.empty() ? "object" : info.label;
            for (char& c : label) {
                if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' ||
                    c == '<' || c == '>' || c == '|')
                    c = '_';
            }
            return info.sha256.substr(0, 8) + "__" + label;
        }

    } // namespace

    ObjectKind objectKindFromString(const std::string& s) {
        if (s == "idb") return ObjectKind::IdaDatabase;
        if (s == "dll") return ObjectKind::Dll;
        if (s == "snapshot") return ObjectKind::Snapshot;
        if (s == "other") return ObjectKind::Other;
        return ObjectKind::Unknown;
    }

    const char* objectKindToString(ObjectKind k) {
        switch (k) {
        case ObjectKind::IdaDatabase: return "idb";
        case ObjectKind::Dll: return "dll";
        case ObjectKind::Snapshot: return "snapshot";
        case ObjectKind::Other: return "other";
        case ObjectKind::Unknown: break;
        }
        return "unknown";
    }

    Pool::Pool(fs::path poolDir, fs::path hotDir)
        : poolDir_(std::move(poolDir)), hotDir_(std::move(hotDir)) {}

    bool Pool::init(std::string* error) {
        std::error_code ec;
        fs::create_directories(poolDir_ / "objects", ec);
        if (ec) {
            if (error)
                *error = "не удалось создать пул: " + ec.message();
            return false;
        }
        fs::create_directories(hotDir_, ec);
        if (ec) {
            if (error)
                *error = "не удалось создать горячий кэш: " + ec.message();
            return false;
        }
        return loadIndex(error);
    }

    fs::path Pool::objectPath(const std::string& sha256) const {
        // Разбиваем на подкаталоги по первым 2 символам: в одном каталоге
        // не будет десятков тысяч файлов.
        std::string prefix = sha256.size() >= 2 ? sha256.substr(0, 2) : "00";
        return poolDir_ / "objects" / prefix / (sha256 + ".zst");
    }

    fs::path Pool::hotPath(const ObjectInfo& info) const {
        return hotDir_ / hotFileName(info);
    }

    std::string Pool::hashFile(const fs::path& p, std::string* error) {
        std::ifstream in(p, std::ios::binary);
        if (!in.is_open()) {
            if (error)
                *error = "не открывается: " + p.string();
            return {};
        }

        // Файлы бывают по 600+ МБ, поэтому считаем потоково.
        struct StreamHasher {
            std::uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                  0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
            std::uint64_t total = 0;
            unsigned char blockBuf[64]{};
            std::size_t bufLen = 0;

            static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

            void block(const unsigned char* p) {
                static constexpr std::uint32_t K[64] = {
                    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
                    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
                    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
                    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
                    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
                };
                std::uint32_t w[64];
                for (int i = 0; i < 16; ++i) {
                    w[i] = (static_cast<std::uint32_t>(p[i * 4]) << 24) |
                           (static_cast<std::uint32_t>(p[i * 4 + 1]) << 16) |
                           (static_cast<std::uint32_t>(p[i * 4 + 2]) << 8) |
                           static_cast<std::uint32_t>(p[i * 4 + 3]);
                }
                for (int i = 16; i < 64; ++i) {
                    std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                    std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
                }
                std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
                for (int i = 0; i < 64; ++i) {
                    std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
                    std::uint32_t ch = (e & f) ^ (~e & g);
                    std::uint32_t t1 = hh + S1 + ch + K[i] + w[i];
                    std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
                    std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                    std::uint32_t t2 = S0 + maj;
                    hh = g; g = f; f = e; e = d + t1;
                    d = c; c = b; b = a; a = t1 + t2;
                }
                h[0] += a; h[1] += b; h[2] += c; h[3] += d;
                h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
            }

            void update(const unsigned char* data, std::size_t len) {
                total += len;
                while (len > 0) {
                    if (bufLen == 0 && len >= 64) {
                        block(data);
                        data += 64;
                        len -= 64;
                        continue;
                    }
                    std::size_t take = 64 - bufLen;
                    if (take > len) take = len;
                    std::memcpy(blockBuf + bufLen, data, take);
                    bufLen += take;
                    data += take;
                    len -= take;
                    if (bufLen == 64) { block(blockBuf); bufLen = 0; }
                }
            }

            std::string finish() {
                std::uint64_t bits = total * 8;
                unsigned char pad = 0x80;
                update(&pad, 1);
                unsigned char zero = 0;
                while (bufLen != 56) update(&zero, 1);
                unsigned char lenBuf[8];
                for (int i = 0; i < 8; ++i)
                    lenBuf[i] = static_cast<unsigned char>((bits >> (56 - i * 8)) & 0xFF);
                update(lenBuf, 8);

                static const char* hexd = "0123456789abcdef";
                std::string out(64, '0');
                for (int i = 0; i < 8; ++i) {
                    unsigned char b4[4] = {
                        static_cast<unsigned char>((h[i] >> 24) & 0xFF),
                        static_cast<unsigned char>((h[i] >> 16) & 0xFF),
                        static_cast<unsigned char>((h[i] >> 8) & 0xFF),
                        static_cast<unsigned char>(h[i] & 0xFF)};
                    for (int j = 0; j < 4; ++j) {
                        out[(i * 4 + j) * 2] = hexd[(b4[j] >> 4) & 0xF];
                        out[(i * 4 + j) * 2 + 1] = hexd[b4[j] & 0xF];
                    }
                }
                return out;
            }
        } hasher;

        std::string chunk(1 << 20, '\0');
        while (in) {
            in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
            std::streamsize got = in.gcount();
            if (got <= 0)
                break;
            hasher.update(reinterpret_cast<const unsigned char*>(chunk.data()),
                          static_cast<std::size_t>(got));
        }

        return hasher.finish();
    }

    std::optional<std::string> Pool::put(const fs::path& source, ObjectKind kind,
                                        const std::string& label, const std::string& buildId,
                                        CodecKind codec, int level, std::string* error) {
        std::error_code ec;
        if (!fs::exists(source, ec) || ec) {
            if (error)
                *error = "нет файла: " + source.string();
            return std::nullopt;
        }

        std::uint64_t rawSize = fileSize(source);
        if (rawSize == 0) {
            if (error)
                *error = "пустой файл: " + source.string();
            return std::nullopt;
        }

        std::string sha = hashFile(source, error);
        if (sha.empty())
            return std::nullopt;

        // Уже есть — только обновляем метаданные и LRU.
        for (auto& o : objects_) {
            if (o.sha256 == sha) {
                o.lastUsedAt = nowSec();
                if (o.buildId.empty() && !buildId.empty())
                    o.buildId = buildId;
                if (o.label.empty() && !label.empty())
                    o.label = label;
                dirty_ = true;
                saveIndex(nullptr);
                return sha;
            }
        }

        fs::path dst = objectPath(sha);
        fs::create_directories(dst.parent_path(), ec);

        CodecKind effective = codecAvailable(codec) ? codec : CodecKind::None;
        std::uint64_t writtenRaw = 0;
        if (!compressFile(source, dst, effective, level, &writtenRaw, error))
            return std::nullopt;

        ObjectInfo info;
        info.sha256 = sha;
        info.kind = kind;
        info.label = label;
        info.buildId = buildId;
        info.rawSize = writtenRaw ? writtenRaw : rawSize;
        info.storedSize = fileSize(dst);
        info.codec = effective;
        info.createdAt = nowSec();
        info.lastUsedAt = info.createdAt;

        objects_.push_back(std::move(info));
        dirty_ = true;

        if (!saveIndex(error))
            return std::nullopt;

        return sha;
    }

    bool Pool::touch(const std::string& sha256) {
        for (auto& o : objects_) {
            if (o.sha256 == sha256) {
                o.lastUsedAt = nowSec();
                dirty_ = true;
                saveIndex(nullptr);
                return true;
            }
        }
        return false;
    }

    bool Pool::contains(const std::string& sha256) const {
        for (const auto& o : objects_) {
            if (o.sha256 == sha256)
                return fs::exists(objectPath(sha256));
        }
        return false;
    }

    std::optional<ObjectInfo> Pool::info(const std::string& sha256) const {
        for (const auto& o : objects_) {
            if (o.sha256 == sha256)
                return o;
        }
        return std::nullopt;
    }

    std::vector<ObjectInfo> Pool::list() const {
        return objects_;
    }

    std::vector<ObjectInfo> Pool::listBuild(const std::string& buildId) const {
        std::vector<ObjectInfo> out;
        for (const auto& o : objects_) {
            if (o.buildId == buildId)
                out.push_back(o);
        }
        return out;
    }

    bool Pool::get(const std::string& sha256, const fs::path& destination, std::string* error) {
        auto opt = info(sha256);
        if (!opt) {
            if (error)
                *error = "объект не найден в индексе: " + sha256;
            return false;
        }

        ObjectInfo info = *opt;

        // Горячий кэш: уже распаковано — копируем.
        fs::path hot = hotPath(info);
        std::error_code ec;
        if (fs::exists(hot, ec) && !ec) {
            if (!copyFileTo(hot, destination, error))
                return false;
            touch(sha256);
            return true;
        }

        fs::path obj = objectPath(sha256);
        if (!fs::exists(obj, ec) || ec) {
            if (error)
                *error = "файл объекта отсутствует: " + obj.string();
            return false;
        }

        // Распаковываем сразу в горячий кэш, затем копируем в destination.
        // Так повторное открытие того же билда не тратит время на распаковку.
        fs::create_directories(hot.parent_path(), ec);
        if (!decompressFile(obj, hot, info.codec, nullptr, error))
            return false;

        if (!copyFileTo(hot, destination, error))
            return false;

        touch(sha256);
        return true;
    }

    void Pool::evictHot(std::uint64_t hotLimitBytes, int keepBuilds) {
        struct Entry {
            ObjectInfo info;
            fs::path path;
            std::uint64_t size;
        };

        std::vector<Entry> hot;
        std::uint64_t total = 0;
        std::error_code ec;

        for (const auto& o : objects_) {
            fs::path p = hotPath(o);
            auto sz = fs::file_size(p, ec);
            if (ec) {
                ec.clear();
                continue;
            }
            total += sz;
            hot.push_back({o, p, static_cast<std::uint64_t>(sz)});
        }

        if (hot.empty())
            return;

        // Сколько уникальных билдов сейчас в кэше.
        std::vector<std::string> builds;
        for (const auto& e : hot) {
            auto& b = e.info.buildId;
            if (std::find(builds.begin(), builds.end(), b) == builds.end())
                builds.push_back(b);
        }

        // Сортируем по времени последнего использования: сначала самые старые.
        std::sort(hot.begin(), hot.end(), [](const Entry& a, const Entry& b) {
            return a.info.lastUsedAt < b.info.lastUsedAt;
        });

        // Сначала вытесняем целыми билдами, начиная с самых старых, пока
        // число билдов больше лимита. Так "открытый билд" не остаётся
        // наполовину вытесненным.
        while (static_cast<int>(builds.size()) > keepBuilds) {
            const std::string victim = builds.front();
            builds.erase(builds.begin());
            for (const auto& e : hot) {
                if (e.info.buildId != victim)
                    continue;
                fs::remove(e.path, ec);
                ec.clear();
                total = total >= e.size ? total - e.size : 0;
            }
        }

        // Затем добиваем по объёму, опять с самых старых.
        for (const auto& e : hot) {
            if (total <= hotLimitBytes)
                break;
            if (!fs::exists(e.path, ec) || ec) {
                ec.clear();
                continue;
            }
            fs::remove(e.path, ec);
            ec.clear();
            total = total >= e.size ? total - e.size : 0;
        }
    }

    PoolStats Pool::stats() const {
        PoolStats s;
        s.objectCount = objects_.size();
        std::error_code ec;
        for (const auto& o : objects_) {
            s.totalStored += o.storedSize;
            s.totalRaw += o.rawSize;
            auto hotSize = fs::file_size(hotPath(o), ec);
            if (!ec) {
                ++s.hotCount;
                s.hotBytes += static_cast<std::uint64_t>(hotSize);
            }
            ec.clear();
        }
        return s;
    }

    bool Pool::remove(const std::string& sha256) {
        auto it = std::find_if(objects_.begin(), objects_.end(),
                               [&](const ObjectInfo& o) { return o.sha256 == sha256; });
        if (it == objects_.end())
            return false;

        std::error_code ec;
        fs::remove(objectPath(sha256), ec);
        ec.clear();
        fs::remove(hotPath(*it), ec);

        objects_.erase(it);
        dirty_ = true;
        saveIndex(nullptr);
        return true;
    }

    bool Pool::loadIndex(std::string* error) {
        objects_.clear();
        fs::path idx = poolDir_ / "index.json";
        std::error_code ec;
        if (!fs::exists(idx, ec) || ec)
            return true; // пустой пул — это нормально

        std::ifstream f(idx);
        if (!f.is_open()) {
            if (error)
                *error = "не открывается index.json";
            return false;
        }

        json j = json::parse(f, nullptr, false);
        if (j.is_discarded() || !j.is_object()) {
            if (error)
                *error = "index.json повреждён";
            return false;
        }

        auto arr = j.find("objects");
        if (arr == j.end() || !arr->is_array())
            return true;

        for (const auto& o : *arr) {
            if (!o.is_object())
                continue;
            ObjectInfo info;
            info.sha256 = o.value("sha256", std::string{});
            if (info.sha256.empty())
                continue;
            info.kind = objectKindFromString(o.value("kind", std::string{"unknown"}));
            info.label = o.value("label", std::string{});
            info.buildId = o.value("buildId", std::string{});
            info.rawSize = o.value("rawSize", std::uint64_t{0});
            info.storedSize = o.value("storedSize", std::uint64_t{0});
            info.codec = codecFromString(o.value("codec", std::string{"none"}));
            info.createdAt = o.value("createdAt", std::int64_t{0});
            info.lastUsedAt = o.value("lastUsedAt", std::int64_t{0});
            objects_.push_back(std::move(info));
        }

        return true;
    }

    bool Pool::saveIndex(std::string* error) const {
        json j;
        j["version"] = 1;
        json arr = json::array();
        for (const auto& o : objects_) {
            arr.push_back({
                {"sha256", o.sha256},
                {"kind", objectKindToString(o.kind)},
                {"label", o.label},
                {"buildId", o.buildId},
                {"rawSize", o.rawSize},
                {"storedSize", o.storedSize},
                {"codec", codecToString(o.codec)},
                {"createdAt", o.createdAt},
                {"lastUsedAt", o.lastUsedAt},
            });
        }
        j["objects"] = std::move(arr);

        fs::path idx = poolDir_ / "index.json";
        fs::path tmp = idx;
        tmp += ".tmp";

        {
            std::ofstream f(tmp, std::ios::trunc);
            if (!f.is_open()) {
                if (error)
                    *error = "не открывается index.json на запись";
                return false;
            }
            f << j.dump(2) << "\n";
            if (!f.flush()) {
                if (error)
                    *error = "ошибка записи index.json";
                return false;
            }
        }

        std::error_code ec;
        fs::rename(tmp, idx, ec);
        if (ec) {
            fs::remove(idx, ec);
            ec.clear();
            fs::rename(tmp, idx, ec);
            if (ec) {
                fs::remove(tmp, ec);
                if (error)
                    *error = "не удалось обновить index.json: " + ec.message();
                return false;
            }
        }

        return true;
    }

} // namespace core
