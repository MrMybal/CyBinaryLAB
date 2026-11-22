#include "detail.hpp"

#include <miniz.h>
#include <picosha2.h>

#include <fstream>
#include <mutex>

namespace cybinarylab {

using namespace detail;

Error::Error(ErrorCode code, const std::string& message) : std::runtime_error(message), code_(code) {}
ErrorCode Error::code() const noexcept { return code_; }

MemorySource::MemorySource(std::span<const std::uint8_t> bytes) noexcept : bytes_(bytes) {}
Offset MemorySource::size() const noexcept { return bytes_.size(); }

void MemorySource::read(Offset offset, std::span<std::uint8_t> destination) const {
    check_range(*this, {offset, destination.size()});
    if (!destination.empty()) {
        const auto bytes = bytes_.subspan(static_cast<std::size_t>(offset), destination.size());
        std::copy(bytes.begin(), bytes.end(), destination.begin());
    }
}

struct FileSource::State {
    explicit State(const std::filesystem::path& path) : stream(path, std::ios::binary | std::ios::ate) {}
    std::ifstream stream;
    std::mutex mutex;
    Offset size{};
};

FileSource::FileSource(const std::filesystem::path& path) : state_(std::make_unique<State>(path)) {
    require(static_cast<bool>(state_->stream), ErrorCode::io, "Cannot open input file");
    const auto end = state_->stream.tellg();
    require(end >= 0, ErrorCode::io, "Cannot read input file size");
    state_->size = static_cast<Offset>(end);
}

FileSource::~FileSource() = default;
Offset FileSource::size() const noexcept { return state_->size; }

void FileSource::read(Offset offset, std::span<std::uint8_t> destination) const {
    check_range(*this, {offset, destination.size()});
    if (destination.empty()) {
        return;
    }
    require(destination.size() <= static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()),
        ErrorCode::limit_exceeded, "File read too large");
    const std::scoped_lock lock(state_->mutex);
    auto& input = state_->stream;
    input.clear();
    input.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    input.read(reinterpret_cast<char*>(destination.data()), static_cast<std::streamsize>(destination.size()));
    require(static_cast<bool>(input), ErrorCode::io, "Could not read the requested source bytes");
}

SliceSource::SliceSource(const ByteSource& parent, Range range) : parent_(parent), range_(range) {
    check_range(parent, range);
}

Offset SliceSource::size() const noexcept { return range_.length; }

void SliceSource::read(Offset offset, std::span<std::uint8_t> destination) const {
    check_range(*this, {offset, destination.size()});
    parent_.read(range_.offset + offset, destination);
}

Bytes read_bytes(const ByteSource& source, Range range, Offset max_bytes) {
    check_range(source, range);
    Bytes result(sized(range.length, max_bytes));
    if (!result.empty()) {
        source.read(range.offset, result);
    }
    return result;
}

std::string sha256(const ByteSource& source, Range range, std::stop_token stop) {
    picosha2::hash256_one_by_one hasher;
    visit_blocks(source, range, stop, [&](auto bytes) { hasher.process(bytes.begin(), bytes.end()); });
    hasher.finish();
    return picosha2::get_hash_hex_string(hasher);
}

void copy_bytes(const ByteSource& source, Range range, std::ostream& destination, std::stop_token stop) {
    visit_blocks(source, range, stop, [&](auto bytes) {
        destination.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        require(static_cast<bool>(destination), ErrorCode::io, "Could not write the extracted bytes");
    });
}

Bytes detail::inflate(std::span<const std::uint8_t> compressed, std::size_t size, bool zlib_header) {
    require(!compressed.empty(), ErrorCode::invalid_format, "Empty DEFLATE stream");
    // A zero-length output still needs a valid base pointer for the decoder.
    Bytes plain(std::max<std::size_t>(size, 1));
    auto input_size = compressed.size();
    auto output_size = plain.size();
    tinfl_decompressor decoder{};
    tinfl_init(&decoder);
    const auto flags = static_cast<mz_uint32>(TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF
        | (zlib_header ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0));
    const auto status = tinfl_decompress(&decoder, compressed.data(), &input_size,
        plain.data(), plain.data(), &output_size, flags);
    require(status == TINFL_STATUS_DONE && input_size == compressed.size() && output_size == size,
        ErrorCode::invalid_format, "Invalid DEFLATE stream or unexpected decoded size");
    plain.resize(size);
    return plain;
}

} // namespace cybinarylab
