#include <core/config.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;
using nlohmann::json;

namespace core {
    namespace {

        std::string trim(const std::string& s) {
            size_t a = 0;
            while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a])))
                ++a;
            size_t b = s.size();
            while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
                --b;
            return s.substr(a, b - a);
        }

        // Путь из JSON — строка. Пустая строка и null одинаково означают "не задан".
        fs::path pathFrom(const json& j, const char* key, const fs::path& def = {}) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_string())
                return def;
            std::string s = it->get<std::string>();
            if (s.empty())
                return def;
            return fs::path(s);
        }

        std::string stringFrom(const json& j, const char* key, const std::string& def = {}) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_string())
                return def;
            return it->get<std::string>();
        }

        int intFrom(const json& j, const char* key, int def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_number_integer())
                return def;
            return it->get<int>();
        }

        std::uint64_t u64From(const json& j, const char* key, std::uint64_t def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_number_unsigned())
                return def;
            return it->get<std::uint64_t>();
        }

        bool boolFrom(const json& j, const char* key, bool def) {
            auto it = j.find(key);
            if (it == j.end() || !it->is_boolean())
                return def;
            return it->get<bool>();
        }

    } // namespace

    Config defaults(const fs::path& appDir) {
        Config c;

        c.storage.poolDir = appDir / "pool";
        c.storage.hotCacheDir = appDir / "hot";

        c.steam.sessionFile = appDir / "data" / "steam.json";


        c.sourcePath = appDir / "config.json";
        return c;
    }

    std::optional<fs::path> findLegacyIni(const fs::path& appDir) {
        // v1: <exe_dir>/data/config.ini
        fs::path p = appDir / "data" / "config.ini";
        std::error_code ec;
        if (fs::exists(p, ec) && !ec)
            return p;
        return std::nullopt;
    }

    namespace {

        // v1 config.ini — плоский key=value, единственный значимый ключ ida_path.
        std::optional<std::string> readLegacyIdaPath(const fs::path& ini) {
            std::ifstream f(ini);
            if (!f.is_open())
                return std::nullopt;

            std::string line;
            while (std::getline(f, line)) {
                line = trim(line);
                if (line.empty() || line[0] == '#' || line[0] == ';')
                    continue;
                size_t eq = line.find('=');
                if (eq == std::string::npos)
                    continue;
                std::string key = trim(line.substr(0, eq));
                std::string value = trim(line.substr(eq + 1));
                if (key == "ida_path" && !value.empty())
                    return value;
            }
            return std::nullopt;
        }

    } // namespace

    LoadResult loadFile(const fs::path& configPath) {
        LoadResult r;
        r.config.sourcePath = configPath;

        std::error_code ec;
        if (!fs::exists(configPath, ec) || ec) {
            r.config = defaults(configPath.parent_path());
            r.config.sourcePath = configPath;
            r.created = true;

            // Подхватываем v1, если он есть рядом.
            if (auto legacy = findLegacyIni(configPath.parent_path())) {
                if (auto ida = readLegacyIdaPath(*legacy)) {
                    r.config.ida.path = fs::path(*ida);
                    r.migrated = true;
                }
            }
            return r;
        }

        std::ifstream f(configPath);
        if (!f.is_open()) {
            r.config = defaults(configPath.parent_path());
            r.config.sourcePath = configPath;
            r.hadErrors = true;
            r.error = "не удалось открыть " + configPath.string();
            return r;
        }

        json j = json::parse(f, nullptr, false);
        if (j.is_discarded() || !j.is_object()) {
            r.config = defaults(configPath.parent_path());
            r.config.sourcePath = configPath;
            r.hadErrors = true;
            r.error = "config.json повреждён, используются умолчания";
            return r;
        }

        Config& c = r.config;
        c = defaults(configPath.parent_path());
        c.sourcePath = configPath;

        if (auto it = j.find("ida"); it != j.end() && it->is_object()) {
            c.ida.path = pathFrom(*it, "path");
            c.ida.version = stringFrom(*it, "version");
            c.ida.bridge_port_file = pathFrom(*it, "bridgePortFile");
        }

        if (auto it = j.find("game"); it != j.end() && it->is_object()) {
            c.game.installDir = pathFrom(*it, "installDir");
            c.game.appId = intFrom(*it, "appId", 730);
        }

        if (auto it = j.find("storage"); it != j.end() && it->is_object()) {
            if (auto p = pathFrom(*it, "poolDir"); !p.empty())
                c.storage.poolDir = p;
            if (auto p = pathFrom(*it, "hotCacheDir"); !p.empty())
                c.storage.hotCacheDir = p;
            c.storage.hotCacheLimitGb = u64From(*it, "hotCacheLimitGb", c.storage.hotCacheLimitGb);
            c.storage.hotCacheKeepBuilds = intFrom(*it, "hotCacheKeepBuilds", c.storage.hotCacheKeepBuilds);
            c.storage.compression = stringFrom(*it, "compression", c.storage.compression);
            c.storage.compressionLevel = intFrom(*it, "compressionLevel", c.storage.compressionLevel);
            c.storage.maxHistoryDays = intFrom(*it, "maxHistoryDays", c.storage.maxHistoryDays);
        }

        if (auto it = j.find("steam"); it != j.end() && it->is_object()) {
            if (auto t = it->find("refreshToken"); t != it->end() && t->is_string())
                c.steam.refreshToken = t->get<std::string>();
            if (auto p = pathFrom(*it, "sessionFile"); !p.empty())
                c.steam.sessionFile = p;
            c.steam.fileListOnly = boolFrom(*it, "fileListOnly", c.steam.fileListOnly);
        }

        if (auto it = j.find("ui"); it != j.end() && it->is_object()) {
            c.ui.theme = stringFrom(*it, "theme", c.ui.theme);
            c.ui.language = stringFrom(*it, "language", c.ui.language);
        }

        if (auto it = j.find("modules"); it != j.end() && it->is_array()) {
            for (const auto& m : *it) {
                if (m.is_string())
                    c.modules.push_back(m.get<std::string>());
            }
        }

        return r;
    }

    LoadResult load(const fs::path& appDir) {
        return loadFile(appDir / "config.json");
    }

    bool save(const Config& config, std::string* error) {
        auto fail = [&](const std::string& msg) {
            if (error)
                *error = msg;
            return false;
        };

        json j;
        j["ida"] = {
            {"path", config.ida.path.empty() ? "" : config.ida.path.generic_string()},
            {"version", config.ida.version},
            {"bridgePortFile", config.ida.bridge_port_file.empty()
                                   ? ""
                                   : config.ida.bridge_port_file.generic_string()},
        };
        j["game"] = {
            {"installDir", config.game.installDir.empty() ? "" : config.game.installDir.generic_string()},
            {"appId", config.game.appId},
        };
        j["storage"] = {
            {"poolDir", config.storage.poolDir.generic_string()},
            {"hotCacheDir", config.storage.hotCacheDir.generic_string()},
            {"hotCacheLimitGb", config.storage.hotCacheLimitGb},
            {"hotCacheKeepBuilds", config.storage.hotCacheKeepBuilds},
            {"compression", config.storage.compression},
            {"compressionLevel", config.storage.compressionLevel},
            {"maxHistoryDays", config.storage.maxHistoryDays},
        };
        j["steam"] = {
            {"refreshToken", config.steam.refreshToken ? json(*config.steam.refreshToken) : json(nullptr)},
            {"sessionFile", config.steam.sessionFile.generic_string()},
            {"fileListOnly", config.steam.fileListOnly},
        };
        j["ui"] = {
            {"theme", config.ui.theme},
            {"language", config.ui.language},
        };
        j["modules"] = config.modules;

        fs::path target = config.sourcePath;
        if (target.empty())
            return fail("не задан путь config.json");

        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
        if (ec)
            return fail("не удалось создать каталог: " + ec.message());

        // Атомарная запись: tmp -> rename. Иначе при сбое останется
        // обрезанный JSON и настройки потеряются.
        fs::path tmp = target;
        tmp += ".tmp";

        {
            std::ofstream f(tmp, std::ios::trunc);
            if (!f.is_open())
                return fail("не удалось открыть на запись: " + tmp.string());
            f << j.dump(4) << "\n";
            if (!f.flush())
                return fail("ошибка записи: " + tmp.string());
        }

        fs::rename(tmp, target, ec);
        if (ec) {
            // На Windows rename поверх существующего файла может не сработать.
            fs::remove(target, ec);
            ec.clear();
            fs::rename(tmp, target, ec);
            if (ec) {
                fs::remove(tmp, ec);
                return fail("не удалось переименовать: " + ec.message());
            }
        }

        return true;
    }

} // namespace core
