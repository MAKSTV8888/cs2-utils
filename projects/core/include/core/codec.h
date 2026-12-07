#pragma once

// core/codec.h — сжатие объектов пула.
//
// Вынесено в интерфейс, чтобы pool не зависел от конкретной библиотеки.
// Сейчас есть только None (копия) и Zstd (если подключён CS2_USE_ZSTD).
//
// Почему zstd, а не lzma: замер на реальных .i64 (docs/i64-probe-results.md)
// дал 7.3x у lzma:1 против ~4.4x у обычного deflate, но lzma в C++ требует
// liblzma с её сборкой, а zstd — один amalgamated-файл и уровень 19 даёт
// те же 9x ценой большего времени. Уровень выбирается в конфиге.

#include <cstdint>
#include <filesystem>
#include <string>

namespace core {

    enum class CodecKind { None, Zstd };

    CodecKind codecFromString(const std::string& s);
    const char* codecToString(CodecKind k);

    // Есть ли собранная поддержка zstd. Если false — pool пишет без сжатия,
    // даже если в конфиге указано "zstd".
    bool codecAvailable(CodecKind k);

    // Сжимает src в dst. Возвращает false и текст ошибки при неудаче.
    // Уровень имеет смысл только для Zstd (1..22); для None игнорируется.
    bool compressFile(const std::filesystem::path& src,
                      const std::filesystem::path& dst,
                      CodecKind kind,
                      int level,
                      std::uint64_t* outRawBytes,
                      std::string* error);

    // Распаковывает. Для None — побайтовое копирование.
    bool decompressFile(const std::filesystem::path& src,
                        const std::filesystem::path& dst,
                        CodecKind kind,
                        std::uint64_t* outBytes,
                        std::string* error);

} // namespace core
