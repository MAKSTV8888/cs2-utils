#include <core/codec.h>

#include <fstream>

#ifdef CS2_USE_ZSTD
#include <zstd.h>
#endif

namespace fs = std::filesystem;

namespace core {

    CodecKind codecFromString(const std::string& s) {
        if (s == "zstd")
            return CodecKind::Zstd;
        return CodecKind::None;
    }

    const char* codecToString(CodecKind k) {
        switch (k) {
        case CodecKind::Zstd: return "zstd";
        case CodecKind::None: return "none";
        }
        return "none";
    }

    bool codecAvailable(CodecKind k) {
        switch (k) {
        case CodecKind::None: return true;
        case CodecKind::Zstd:
#ifdef CS2_USE_ZSTD
            return true;
#else
            return false;
#endif
        }
        return false;
    }

    namespace {

        bool copyStream(const fs::path& src, const fs::path& dst, std::uint64_t* outBytes,
                        std::string* error) {
            std::ifstream in(src, std::ios::binary);
            if (!in.is_open()) {
                if (error)
                    *error = "не открывается на чтение: " + src.string();
                return false;
            }

            std::ofstream out(dst, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                if (error)
                    *error = "не открывается на запись: " + dst.string();
                return false;
            }

            std::uint64_t total = 0;
            char buf[1 << 16];
            while (in) {
                in.read(buf, sizeof(buf));
                std::streamsize got = in.gcount();
                if (got <= 0)
                    break;
                out.write(buf, got);
                if (!out) {
                    if (error)
                        *error = "ошибка записи: " + dst.string();
                    return false;
                }
                total += static_cast<std::uint64_t>(got);
            }

            if (outBytes)
                *outBytes = total;
            return true;
        }

    } // namespace

    bool compressFile(const fs::path& src, const fs::path& dst, CodecKind kind, int level,
                      std::uint64_t* outRawBytes, std::string* error) {
        if (kind == CodecKind::None || !codecAvailable(kind)) {
            (void)level; // для копирования уровень не нужен
            return copyStream(src, dst, outRawBytes, error);
        }

#ifdef CS2_USE_ZSTD
        std::ifstream in(src, std::ios::binary);
        if (!in.is_open()) {
            if (error)
                *error = "не открывается на чтение: " + src.string();
            return false;
        }

        in.seekg(0, std::ios::end);
        std::streamoff rawSize = in.tellg();
        in.seekg(0, std::ios::beg);
        if (rawSize < 0) {
            if (error)
                *error = "не удалось определить размер: " + src.string();
            return false;
        }

        int lvl = level;
        if (lvl < 1) lvl = 1;
        if (lvl > 22) lvl = 22;

        fs::path tmp = dst;
        tmp += ".part";

        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            if (error)
                *error = "не открывается на запись: " + tmp.string();
            return false;
        }

        ZSTD_CCtx* cctx = ZSTD_createCCtx();
        if (!cctx) {
            if (error)
                *error = "ZSTD_createCCtx";
            return false;
        }

        std::string errText;
        bool ok = ZSTD_isError(ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, lvl)) == 0;
        if (ok) {
            ZSTD_CCtx_setParameter(cctx, ZSTD_c_checksumFlag, 1);
            // Размер известен заранее — zstd запишет его в заголовок,
            // и распаковка сможет выделить буфер одним куском.
            ZSTD_CCtx_setParameter(cctx, ZSTD_c_contentSizeFlag, 1);
        }

        const std::size_t kInSize = 1 << 20;
        const std::size_t kOutSize = ZSTD_CStreamOutSize();
        std::string inBuf(kInSize, '\0');
        std::string outBuf(kOutSize, '\0');

        ZSTD_inBuffer input{inBuf.data(), 0, 0};
        bool last = false;

        while (ok) {
            if (input.pos == input.size && !last) {
                in.read(&inBuf[0], static_cast<std::streamsize>(kInSize));
                std::streamsize got = in.gcount();
                if (got <= 0) {
                    last = true;
                    input = {nullptr, 0, 0};
                }
                else {
                    input = {inBuf.data(), static_cast<std::size_t>(got), 0};
                }
            }

            ZSTD_outBuffer output{outBuf.data(), kOutSize, 0};
            std::size_t res = last ? ZSTD_compressStream2(cctx, &output, &input, ZSTD_e_end)
                                   : ZSTD_compressStream2(cctx, &output, &input, ZSTD_e_continue);
            if (ZSTD_isError(res)) {
                errText = ZSTD_getErrorName(res);
                ok = false;
                break;
            }

            if (output.pos > 0)
                out.write(outBuf.data(), static_cast<std::streamsize>(output.pos));

            if (last && res == 0)
                break;
        }

        ZSTD_freeCCtx(cctx);

        if (!ok || !out) {
            out.close();
            std::error_code ec;
            fs::remove(tmp, ec);
            if (error)
                *error = errText.empty() ? "ошибка сжатия" : errText;
            return false;
        }

        out.close();

        std::error_code ec;
        fs::rename(tmp, dst, ec);
        if (ec) {
            fs::remove(dst, ec);
            ec.clear();
            fs::rename(tmp, dst, ec);
            if (ec) {
                fs::remove(tmp, ec);
                if (error)
                    *error = "не удалось переименовать: " + ec.message();
                return false;
            }
        }

        if (outRawBytes)
            *outRawBytes = static_cast<std::uint64_t>(rawSize);
        return true;
#else
        if (error)
            *error = "zstd не скомпилирован (CS2_USE_ZSTD)";
        return false;
#endif
    }

    bool decompressFile(const fs::path& src, const fs::path& dst, CodecKind kind,
                        std::uint64_t* outBytes, std::string* error) {
        if (kind == CodecKind::None || !codecAvailable(kind))
            return copyStream(src, dst, outBytes, error);

#ifdef CS2_USE_ZSTD
        std::ifstream in(src, std::ios::binary);
        if (!in.is_open()) {
            if (error)
                *error = "не открывается на чтение: " + src.string();
            return false;
        }

        ZSTD_DCtx* dctx = ZSTD_createDCtx();
        if (!dctx) {
            if (error)
                *error = "ZSTD_createDCtx";
            return false;
        }

        fs::path tmp = dst;
        tmp += ".part";

        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            ZSTD_freeDCtx(dctx);
            if (error)
                *error = "не открывается на запись: " + tmp.string();
            return false;
        }

        const std::size_t kInSize = ZSTD_DStreamInSize();
        const std::size_t kOutSize = ZSTD_DStreamOutSize();
        std::string inBuf(kInSize, '\0');
        std::string outBuf(kOutSize, '\0');

        ZSTD_inBuffer input{inBuf.data(), 0, 0};
        std::uint64_t total = 0;
        bool ok = true;
        std::string errText;
        bool eof = false;
        std::size_t lastRes = 1;

        while (ok) {
            if (input.pos == input.size && !eof) {
                in.read(&inBuf[0], static_cast<std::streamsize>(kInSize));
                std::streamsize got = in.gcount();
                if (got <= 0) {
                    eof = true;
                    input = {nullptr, 0, 0};
                }
                else {
                    input = {inBuf.data(), static_cast<std::size_t>(got), 0};
                }
            }

            ZSTD_outBuffer output{outBuf.data(), kOutSize, 0};
            std::size_t res = ZSTD_decompressStream(dctx, &output, &input);
            if (ZSTD_isError(res)) {
                errText = ZSTD_getErrorName(res);
                ok = false;
                break;
            }
            lastRes = res;

            if (output.pos > 0) {
                out.write(outBuf.data(), static_cast<std::streamsize>(output.pos));
                total += output.pos;
            }

            if (eof && input.pos == input.size && res == 0)
                break;
            if (eof && input.pos == input.size) {
                // Поток не завершён, а данные кончились
                errText = "файл обрезан";
                ok = false;
            }
        }

        ZSTD_freeDCtx(dctx);

        if (ok && !eof && lastRes != 0)
            ok = true; // дочитали до конца потока

        if (!ok || !out) {
            out.close();
            std::error_code ec;
            fs::remove(tmp, ec);
            if (error)
                *error = errText.empty() ? "ошибка распаковки" : errText;
            return false;
        }

        out.close();

        std::error_code ec;
        fs::rename(tmp, dst, ec);
        if (ec) {
            fs::remove(dst, ec);
            ec.clear();
            fs::rename(tmp, dst, ec);
            if (ec) {
                fs::remove(tmp, ec);
                if (error)
                    *error = "не удалось переименовать: " + ec.message();
                return false;
            }
        }

        if (outBytes)
            *outBytes = total;
        return true;
#else
        if (error)
            *error = "zstd не скомпилирован (CS2_USE_ZSTD)";
        return false;
#endif
    }

} // namespace core
