#pragma once

// core/sha256.h — SHA-256 для адресации объектов пула.

#include <cstddef>
#include <string>

namespace core {

    // hex в нижнем регистре, 64 символа.
    std::string sha256Hex(const void* data, std::size_t len);

} // namespace core
