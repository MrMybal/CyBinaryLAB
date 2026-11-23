#pragma once

#include <cybinarylab/source.hpp>

#include <string>

namespace cybinarylab {

// Lowercase hexadecimal digests, computed together in one pass over the range.
// MD5 and SHA-1 exist to match known-file databases; prefer SHA-256 to identify evidence.
struct Digests {
    std::string md5;
    std::string sha1;
    std::string sha256;
};

[[nodiscard]] CYBINARYLAB_EXPORT Digests digests(
    const ByteSource& source, Range range, std::stop_token stop = {});

} // namespace cybinarylab
