#include <cybinarylab/cybinarylab.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string_view>
#include <iomanip>

namespace {

using namespace cybinarylab;
using namespace std::string_view_literals;

constexpr auto abc_hash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"sv;

void check(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class Call>
void expect(ErrorCode code, Call call) {
    try {
        call();
    } catch (const Error& error) {
        if (error.code() != code) throw;
        return;
    }
    throw std::runtime_error("Expected CyBinaryLab error");
}

void append(Bytes& bytes, std::string_view value) {
    bytes.insert(bytes.end(), value.begin(), value.end());
}

void append(Bytes& bytes, const Bytes& value) {
    bytes.insert(bytes.end(), value.begin(), value.end());
}

void le(Bytes& bytes, std::uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
}

void be(Bytes& bytes, std::uint32_t value) {
    for (unsigned i = 4; i != 0; --i) bytes.push_back(static_cast<std::uint8_t>(value >> ((i - 1) * 8)));
}

std::uint32_t fixture_crc(std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xffffffffu;
    for (auto value : bytes) {
        crc ^= value;
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 1u) != 0) crc = (crc >> 1) ^ 0xedb88320u;
            else crc >>= 1;
        }
    }
    return crc ^ 0xffffffffu;
}

void png_chunk(Bytes& bytes, std::string_view name, const Bytes& payload) {
    be(bytes, static_cast<std::uint32_t>(payload.size()));
    const auto offset = bytes.size();
    append(bytes, name);
    append(bytes, payload);
    be(bytes, fixture_crc(std::span(bytes).subspan(offset)));
}

Bytes png_fixture() {
    Bytes bytes;
    append(bytes, "\x89PNG\r\n\x1a\n"sv);
    png_chunk(bytes, "IHDR", {0,0,0,8, 0,0,0,5, 8,0,0,0,0});
    // zlib stream with scanline filters None, Sub, Up, Average and Paeth.
    png_chunk(bytes, "IDAT", {0x78,0x9c,0x63,0x60,0x64,0x60,0x64,0,0x22,0x46,0x46,0x16,0x46,0x08});
    png_chunk(bytes, "IDAT", {0x60,0x82,0xd2,0x8c,0xcc,0x0c,0x50,0,0x93,0x61,0x04,0,0x03,0xc0,0,0x2a});
    png_chunk(bytes, "IEND", {});
    return bytes;
}

Bytes zip_fixture(const std::vector<std::string_view>& names,
    bool deflated = false, bool use_descriptor = false, bool empty = false,
    std::span<const std::string_view> stored_content = {}) {
    Bytes archive;
    Bytes directory;
    std::size_t index = 0;
    for (const auto name : names) {
        const auto plain = empty ? ""sv : stored_content.empty() ? "abc"sv : stored_content[index];
        const auto plain_size = static_cast<std::uint32_t>(plain.size());
        const auto crc = fixture_crc({reinterpret_cast<const std::uint8_t*>(plain.data()), plain.size()});
        const Bytes content = empty ? Bytes{3, 0}
            : deflated ? Bytes{0x4b, 0x4c, 0x4a, 0x06, 0} : Bytes(plain.begin(), plain.end());
        const auto packed_size = static_cast<std::uint32_t>(content.size());
        ++index;
        const auto local = static_cast<std::uint32_t>(archive.size());
        const auto name_size = static_cast<std::uint32_t>(name.size());
        const auto flags = use_descriptor ? 8u : 0u;
        const auto method = deflated ? 8u : 0u;
        append(archive, "PK\x03\x04"sv);
        le(archive, 20, 2); le(archive, flags, 2); le(archive, method, 2); le(archive, 0, 4);
        le(archive, use_descriptor ? 0 : crc, 4);
        le(archive, use_descriptor ? 0 : packed_size, 4);
        le(archive, use_descriptor ? 0 : plain_size, 4);
        le(archive, name_size, 2); le(archive, 0, 2);
        append(archive, name);
        append(archive, content);
        if (use_descriptor) {
            append(archive, "PK\x07\x08"sv);
            le(archive, crc, 4); le(archive, packed_size, 4); le(archive, plain_size, 4);
        }
        append(directory, "PK\x01\x02"sv);
        le(directory, 20, 2); le(directory, 20, 2); le(directory, flags, 2); le(directory, method, 2);
        le(directory, 0, 4); le(directory, crc, 4); le(directory, packed_size, 4); le(directory, plain_size, 4);
        le(directory, name_size, 2); le(directory, 0, 2); le(directory, 0, 2); le(directory, 0, 2);
        le(directory, 0, 2); le(directory, 0, 4); le(directory, local, 4);
        append(directory, name);
    }
    const auto central = static_cast<std::uint32_t>(archive.size());
    append(archive, directory);
    append(archive, "PK\x05\x06"sv);
    le(archive, 0, 2); le(archive, 0, 2);
    le(archive, static_cast<std::uint32_t>(names.size()), 2);
    le(archive, static_cast<std::uint32_t>(names.size()), 2);
    le(archive, static_cast<std::uint32_t>(directory.size()), 4);
    le(archive, central, 4); le(archive, 0, 2);
    return archive;
}

struct Zip64Fixture {
    Bytes prefix;
    Bytes suffix;
    Offset suffix_offset{};
};

Zip64Fixture zip64_fixture(Offset content_size, bool descriptor, bool marker, bool extensible) {
    constexpr auto saturated = std::uint64_t{0xffffffff};
    const auto crc = std::uint32_t{0x352441c2};
    Zip64Fixture result;
    auto& local = result.prefix;
    const auto flags = descriptor ? 8u : 0u;
    append(local, "PK\x03\x04"sv);
    le(local, 45, 2); le(local, flags, 2); le(local, 0, 2); le(local, 0, 4);
    le(local, descriptor ? 0 : crc, 4);
    le(local, saturated, 4); le(local, saturated, 4);
    le(local, 1, 2); le(local, 20, 2); append(local, "a");
    le(local, 1, 2); le(local, 16, 2);
    le(local, descriptor ? 0 : content_size, 8); le(local, descriptor ? 0 : content_size, 8);
    result.suffix_offset = local.size() + content_size;
    if (content_size == 3) append(local, "abc");

    auto& tail = result.suffix;
    if (descriptor) {
        if (marker) append(tail, "PK\x07\x08"sv);
        le(tail, crc, 4); le(tail, content_size, 8); le(tail, content_size, 8);
    }
    const auto central_offset = result.suffix_offset + tail.size();
    const auto central_start = tail.size();
    append(tail, "PK\x01\x02"sv);
    le(tail, 45, 2); le(tail, 45, 2); le(tail, flags, 2); le(tail, 0, 2); le(tail, 0, 4);
    le(tail, crc, 4); le(tail, saturated, 4); le(tail, saturated, 4);
    le(tail, 1, 2); le(tail, 32, 2); le(tail, 0, 2); le(tail, 0xffff, 2);
    le(tail, 0, 2); le(tail, 0, 4); le(tail, saturated, 4);
    append(tail, "a");
    le(tail, 1, 2); le(tail, 28, 2);
    le(tail, content_size, 8); le(tail, content_size, 8); le(tail, 0, 8); le(tail, 0, 4);
    const auto central_size = tail.size() - central_start;
    const auto end_offset = result.suffix_offset + tail.size();
    append(tail, "PK\x06\x06"sv);
    le(tail, extensible ? 56 : 44, 8);
    le(tail, 45, 2); le(tail, 45, 2); le(tail, 0, 4); le(tail, 0, 4);
    le(tail, 1, 8); le(tail, 1, 8); le(tail, central_size, 8); le(tail, central_offset, 8);
    if (extensible) {
        le(tail, 0x1234, 2); le(tail, 6, 4); append(tail, "sector");
    }
    append(tail, "PK\x06\x07"sv);
    le(tail, 0, 4); le(tail, end_offset, 8); le(tail, 1, 4);
    append(tail, "PK\x05\x06"sv);
    le(tail, 0, 2); le(tail, 0, 2); le(tail, 0xffff, 2); le(tail, 0xffff, 2);
    le(tail, saturated, 4); le(tail, saturated, 4); le(tail, 0, 2);
    return result;
}

class SparseZip final : public ByteSource {
public:
    explicit SparseZip(Zip64Fixture fixture) : fixture_(std::move(fixture)) {}
    Offset size() const noexcept override { return fixture_.suffix_offset + fixture_.suffix.size(); }
    void read(Offset offset, std::span<std::uint8_t> target) const override {
        check(extent().contains({offset, target.size()}), "Sparse read extent");
        bytes_read += target.size();
        std::ranges::fill(target, 0);
        const auto overlay = [&](std::span<const std::uint8_t> from, Offset start) {
            const auto first = std::max(start, offset);
            const auto end = std::min(start + from.size(), offset + target.size());
            if (first >= end) return;
            std::ranges::copy(from.subspan(static_cast<std::size_t>(first - start), static_cast<std::size_t>(end - first)),
                target.begin() + static_cast<std::ptrdiff_t>(first - offset));
        };
        overlay(fixture_.prefix, 0);
        overlay(fixture_.suffix, fixture_.suffix_offset);
    }
    mutable Offset bytes_read{};

private:
    Zip64Fixture fixture_;
};

void test_zip64() {
    for (const bool marker : {false, true}) {
        auto fixture = zip64_fixture(3, true, marker, true);
        const auto expected_size = fixture.prefix.size() + fixture.suffix.size();
        Bytes evidence(41, 0);
        append(evidence, fixture.prefix);
        append(evidence, fixture.suffix);
        append(evidence, "trailing");
        const MemorySource source(evidence);
        const auto scan = SignatureScanner{}.scan(source, source.extent());
        check(scan.hits.size() == 1 && scan.hits[0].bytes == Range{41, expected_size},
            "Carve embedded ZIP64 including extensible data and descriptor");
        const auto archive = inspect_zip(source, *scan.hits[0].bytes);
        check(archive.zip64 && archive.entries.size() == 1 && archive.entries[0].zip64, "ZIP64 metadata");
        check(read_zip_entry(source, archive.entries[0], 16) == Bytes{'a','b','c'}, "ZIP64 member content");
        const auto annotation = annotate_detection(source, scan.hits[0]);
        const auto directory = std::ranges::find(annotation.children, "Central directory", &HexAnnotation::label);
        check(annotation.label == "ZIP64" && directory != annotation.children.end()
            && directory->bytes == archive.central_directory && directory->children.size() == 1
            && directory->children[0].bytes == archive.entries[0].central_record, "ZIP64 structure annotations");
        const auto crc = std::ranges::find(directory->children[0].children, "CRC-32", &HexAnnotation::label);
        check(crc != directory->children[0].children.end()
            && inspect_integer(source, crc->bytes, ByteOrder::little_endian).unsigned_value == archive.entries[0].crc32,
            "Inspect CRC directly from the annotated byte range");
        evidence[41 + expected_size - 22 - 20 + 16] = 2;
        expect(ErrorCode::unsupported, [&] {
            (void)inspect_zip_at_end_record(source, source.extent(), 41 + expected_size - 22);
        });
    }

    // Python's force_zip64 writes a ZIP64 local header even when the central directory stays classic.
    auto small = zip64_fixture(3, false, false, false);
    auto classic = zip_fixture({"a"});
    const auto end_size = classic.size() - (30 + 1 + 3);
    const auto central_offset = small.prefix.size();
    auto classic_end = Bytes(classic.end() - static_cast<std::ptrdiff_t>(end_size), classic.end());
    classic_end[classic_end.size() - 22 + 16] = static_cast<std::uint8_t>(central_offset);
    append(small.prefix, classic_end);
    const MemorySource local_only(small.prefix);
    check(inspect_zip(local_only, local_only.extent()).zip64, "ZIP64 local extra with classic archive trailer");

    constexpr auto large = (Offset{1} << 32) + 17;
    const SparseZip sparse(zip64_fixture(large, false, false, false));
    const auto indexed = inspect_zip(sparse, sparse.extent(), {.max_validation_bytes = 1024});
    check(indexed.zip64 && indexed.central_directory.offset > (Offset{1} << 32)
        && indexed.entries[0].uncompressed_size == large && sparse.bytes_read < 128 * 1024,
        "Index a sparse ZIP64 above 4 GiB without scanning member content");
    expect(ErrorCode::limit_exceeded, [&] { (void)read_zip_entry(sparse, indexed.entries[0], 1024); });
}

void test_streamed_zip_entry() {
    Bytes payload(200'000);
    for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<std::uint8_t>(i % 251);
    // Uncompressed DEFLATE blocks exercise the input buffer and the rolling output dictionary.
    Bytes deflate;
    for (std::size_t offset = 0; offset < payload.size();) {
        const auto size = std::min<std::size_t>(60'000, payload.size() - offset);
        deflate.push_back(static_cast<std::uint8_t>(offset + size == payload.size()));
        le(deflate, size, 2);
        le(deflate, static_cast<std::uint16_t>(~size), 2);
        const auto block = std::span(payload).subspan(offset, size);
        deflate.insert(deflate.end(), block.begin(), block.end());
        offset += size;
    }
    const MemorySource source(deflate);
    const ZipEntry entry{"payload", source.extent(), source.extent(), payload.size(), fixture_crc(payload), 8, 0, true};
    std::ostringstream copied;
    copy_zip_entry(source, entry, copied, 300'000);
    check(copied.str() == std::string(payload.begin(), payload.end())
        && read_zip_entry(source, entry, 300'000) == payload, "Stream ZIP across input and output blocks");
    verify_zip_entry(source, entry, 300'000);
    auto trailing = deflate;
    trailing.push_back(0x22);
    const MemorySource with_trailing(trailing);
    auto invalid = entry;
    invalid.compressed = with_trailing.extent();
    expect(ErrorCode::invalid_format, [&] { verify_zip_entry(with_trailing, invalid, 300'000); });
}

void test_carving() {
    auto source_bytes = png_fixture();
    const auto png_size = source_bytes.size();
    const auto zip_bytes = zip_fixture({"test.txt"}, true, true);
    append(source_bytes, zip_bytes);
    append(source_bytes, "PK\x03\x04 garbage"sv);
    const MemorySource source(source_bytes);
    const SignatureScanner scanner;
    const auto identity = scanner.identify(source, source.extent());
    check(identity.size() == 1 && identity[0].format == "png" && identity[0].bytes == Range{0, png_size},
        "Identify PNG independently of extension");
    check(extension_matches(identity[0], ".PNG") && !extension_matches(identity[0], ".txt"),
        "Extension mismatch");
    const auto scan = scanner.scan(source, source.extent());
    check(scan.complete && scan.hits.size() == 2 && scan.hits[1].bytes == Range{png_size, zip_bytes.size()},
        "Carve the exact appended ZIP range");
    const SliceSource slice(source, *scan.hits[1].bytes);
    const MemorySource archive(zip_bytes);
    check(sha256(slice, slice.extent()) == sha256(archive, archive.extent()), "Carved archive hash");
    std::ostringstream copied;
    copy_bytes(source, *scan.hits[1].bytes, copied);
    check(copied.str() == std::string(zip_bytes.begin(), zip_bytes.end()), "Carved bytes match fixture");
    const auto info = inspect_zip(source, *scan.hits[1].bytes);
    check(info.entries.size() == 1 && info.entries[0].name == "test.txt", "ZIP inventory");
    check(read_zip_entry(source, info.entries[0], 1024) == Bytes{'a', 'b', 'c'}, "DEFLATE member CRC");
    expect(ErrorCode::limit_exceeded, [&] { (void)read_zip_entry(source, info.entries[0], 2); });
    auto bad_crc = info.entries[0];
    ++bad_crc.crc32;
    expect(ErrorCode::integrity, [&] { (void)read_zip_entry(source, bad_crc, 1024); });
    const auto boundary = 64 * 1024u;
    const auto prefix = boundary - (zip_bytes.size() - 22) - 2;
    Bytes across(prefix, 0);
    append(across, zip_bytes);
    const MemorySource across_source(across);
    const auto across_scan = scanner.scan(across_source, across_source.extent());
    check(across_scan.hits.size() == 1 && across_scan.hits[0].offset == prefix
        && across_scan.hits[0].signature.offset == boundary - 2, "Cross-block EOCD");
    ScanOptions limited;
    limited.max_hits = 1;
    check(!scanner.scan(source, source.extent(), limited).complete, "Report partial scans");
}

void test_formats() {
    SignatureScanner scanner({{"custom", {'q', 'x', 't'}, 2, {"QXT"}, true}});
    const Bytes arbitrary{0, 1, 'q', 'x', 't', 0};
    const MemorySource custom(arbitrary);
    const auto detected = scanner.identify(custom, custom.extent());
    check(detected.size() == 1 && detected[0].signature == Range{2, 3}, "Custom offset signature");
    ScanOptions unverified;
    unverified.include_unverified = true;
    check(scanner.scan(custom, custom.extent(), unverified).hits[0].offset == 0, "Scan custom signature");

    auto invalid_png = png_fixture();
    invalid_png.back() ^= 1;
    const MemorySource broken(invalid_png);
    check(scanner.identify(broken, broken.extent())[0].verification == Verification::invalid, "PNG CRC rejection");
    check(scanner.scan(broken, broken.extent()).hits.empty(), "Invalid PNG omitted from validated artifacts");
    expect(ErrorCode::truncated, [&] { (void)inspect_png(broken, {0, broken.size() - 1}); });

    const auto document = zip_fixture({"[Content_Types].xml", "_rels/.rels", "word/document.xml"});
    const MemorySource office(document);
    check(inspect_zip(office, office.extent()).office_hint == OfficePackageHint::word, "Office layout");
    const auto empty_zip = zip_fixture({});
    const MemorySource empty_archive(empty_zip);
    check(inspect_zip(empty_archive, empty_archive.extent()).entries.empty(), "Empty ZIP container");
    const auto empty_member = zip_fixture({"empty"}, true, false, true);
    const MemorySource empty_data(empty_member);
    const auto members = inspect_zip(empty_data, empty_data.extent());
    check(read_zip_entry(empty_data, members.entries[0], 10).empty(), "Empty DEFLATE member");
}

void test_samples() {
    const auto png = png_fixture();
    const MemorySource image(png);
    const auto pixels = decode_samples(image, image.extent());
    const auto hits = SignatureScanner{}.identify(image, image.extent());
    const auto tree = annotate_detection(image, hits.front());
    const auto header = std::ranges::find(tree.children, "IHDR", &HexAnnotation::label);
    check(header != tree.children.end(), "PNG header annotation");
    const auto width = std::ranges::find(header->children, "Width", &HexAnnotation::label);
    check(width != header->children.end()
        && inspect_integer(image, width->bytes, ByteOrder::big_endian).unsigned_value == pixels.columns,
        "Inspect PNG width directly from its annotation");
    check(pixels.columns == 8 && pixels.rows == 5 && pixels.values[8] == 4 && pixels.values[23] == 12
        && pixels.values[24] == 2 && pixels.values[31] == 10 && pixels.values[39] == 11,
        "Decode all PNG filters");
    BitProfile profile;
    profile.max_bytes = 1;
    check(extract_bits(pixels, profile) == Bytes{0xa5}, "Extract image LSBs");
    check(bit_statistics(pixels, 0, 0).ones + bit_statistics(pixels, 0, 0).zeros == 40, "Bit histogram");
    check(rs_statistics(pixels, 0).groups == 10, "RS horizontal group count");

    Bytes bmp;
    append(bmp, "BM"); le(bmp, 62, 4); le(bmp, 0, 4); le(bmp, 54, 4); le(bmp, 40, 4);
    le(bmp, 1, 4); le(bmp, 2, 4); le(bmp, 1, 2); le(bmp, 24, 2);
    bmp.resize(54);
    append(bmp, Bytes{6,5,4,0, 3,2,1,0});
    const MemorySource bitmap(bmp);
    const auto colors = decode_samples(bitmap, bitmap.extent());
    check(colors.values == std::vector<std::uint16_t>{1,2,3,4,5,6}, "BMP orientation, channel order and padding");

    Bytes wav;
    append(wav, "RIFF"); le(wav, 54, 4); append(wav, "WAVEfmt ");
    le(wav, 16, 4); le(wav, 1, 2); le(wav, 2, 2); le(wav, 8000, 4);
    le(wav, 32000, 4); le(wav, 4, 2); le(wav, 16, 2);
    append(wav, "JUNK"); le(wav, 1, 4); append(wav, Bytes{9,0});
    append(wav, "data"); le(wav, 8, 4);
    le(wav, 0xffff, 2); le(wav, 2, 2); le(wav, 0xfffe, 2); le(wav, 3, 2);
    const MemorySource audio(wav);
    const auto samples = decode_samples(audio, audio.extent());
    check(samples.domain == SampleDomain::audio && samples.sample_rate == 8000
        && bit_plane(samples, 0, 0) == Bytes{1,0} && bit_plane(samples, 1, 0) == Bytes{0,1},
        "Padded RIFF chunk and distinct PCM channels");
}

void test_sources() {
    const Bytes bytes{'a', 'b', 'c'};
    const MemorySource source(bytes);
    check(sha256(source, source.extent()) == abc_hash, "SHA-256 known answer");
    expect(ErrorCode::invalid_argument, [&] { (void)read_bytes(source, {2, 2}, 2); });
    const Bytes four{0,0,1,1};
    const MemorySource series(four);
    const auto points = entropy(series, series.extent(), {2, 1, 4});
    check(points.size() == 4 && points[0].bits_per_byte == 0 && points[1].bits_per_byte == 1
        && points[2].bits_per_byte == 0 && points[3].bytes.length == 1, "Overlapping entropy windows");
    Bytes text_bytes(64 * 1024 - 2, 0);
    append(text_bytes, "printable\0other"sv);
    const MemorySource text_source(text_bytes);
    const auto strings = find_ascii_strings(text_source, text_source.extent(),
        {.min_length = 4, .max_preview_bytes = 3, .max_hits = 1});
    check(!strings.complete && strings.hits.size() == 1
        && strings.hits[0].bytes == Range{64 * 1024 - 2, 9} && strings.hits[0].preview == "pri",
        "ASCII discovery across blocks with bounded previews and results");
    std::stop_source stop;
    stop.request_stop();
    expect(ErrorCode::cancelled, [&] { (void)sha256(source, source.extent(), stop.get_token()); });
}

void test_fragments() {
    constexpr Offset block = 32;
    const auto png = png_fixture();
    const std::array<Offset, 4> sectors{128, 64, 224, 0};
    Bytes disk(256, 0x55);
    for (std::size_t i = 0; i < sectors.size(); ++i) {
        const auto from = std::span(png).subspan(static_cast<std::size_t>(i * block));
        std::ranges::copy(from.first(std::min<std::size_t>(block, from.size())),
            disk.begin() + static_cast<std::ptrdiff_t>(sectors[i]));
    }
    // Duplicate the final payload in another block to prove ambiguous provenance survives.
    std::copy_n(disk.data(), block, disk.data() + block);
    const MemorySource source(disk);
    const MemorySource original(png);
    const auto headers = find_fragment_headers(source, source.extent(), block);
    check(headers.complete && headers.hits.size() == 1 && headers.hits[0].block.offset == sectors[0],
        "Locate an aligned fragmented PNG header");
    check(!find_fragment_headers(source, source.extent(), block, 1).complete, "Header scan work limit");
    FragmentOptions options;
    options.expected_length = png.size();
    const auto recovered = recover_fragmented_blocks(source, source.extent(), headers.hits[0], block, options);
    check(recovered.complete && recovered.recoveries.size() == 2, "Find both valid out-of-order fragment layouts");
    for (const auto& candidate : recovered.recoveries) {
        check(candidate.size == png.size() && candidate.verification == FragmentVerification::checksums
            && candidate.sha256 == sha256(original, original.extent()), "Recovered PNG CRC and SHA-256");
        check(candidate.extents.size() == 4 && candidate.extents[1].physical.offset == sectors[1]
            && candidate.extents.back().logical.offset == 3 * block
            && candidate.extents.back().physical.length == png.size() - 3 * block, "Fragment provenance and trimming");
        std::vector<Range> physical;
        for (const auto& extent : candidate.extents) physical.push_back(extent.physical);
        const FragmentSource view(source, physical);
        std::ostringstream copied;
        copy_bytes(view, view.extent(), copied);
        check(copied.str() == std::string(png.begin(), png.end()), "Recover bytes across physical extents");
    }
    options.max_attempts = 1;
    check(!recover_fragmented_blocks(source, source.extent(), headers.hits[0], block, options).complete,
        "Fragment attempt budget produces a partial search");
    expect(ErrorCode::invalid_argument, [&] {
        (void)recover_fragments(source, FragmentFormat::png, {128, 32}, std::array{Range{144, 32}});
    });

    auto fixture = zip64_fixture(3, true, true, false);
    Bytes archive = fixture.prefix;
    append(archive, fixture.suffix);
    constexpr Offset split = 52; // Split inside the stored payload.
    Bytes backing(1024, 0x55);
    const auto next = std::span(archive).subspan(split);
    constexpr Offset first = 500;
    constexpr Offset second = 5;
    constexpr Offset decoy = 740;
    std::copy_n(archive.begin(), split, backing.begin() + first);
    std::ranges::copy(next, backing.begin() + second);
    std::ranges::copy(next, backing.begin() + decoy);
    backing[decoy] ^= 1;
    const MemorySource fragmented_zip(backing);
    const auto matches = recover_fragments(fragmented_zip, FragmentFormat::zip, {first, split},
        std::array{Range{second, next.size()}, Range{decoy, next.size()}},
        {.expected_length = archive.size(), .max_fragments = 2});
    check(matches.complete && matches.recoveries.size() == 1
        && matches.recoveries[0].extents.back().physical.offset == second,
        "ZIP64 reconstruction validates member CRC and rejects a structurally identical decoy");

    const MemorySource original_zip(archive);
    const auto central = inspect_zip(original_zip, original_zip.extent()).central_directory;
    const auto middle = central.offset + central.length / 2;
    constexpr Offset segment_first = 600;
    constexpr Offset segment_second = 20;
    Bytes physical(1024, 0);
    std::copy_n(archive.begin(), middle, physical.begin() + segment_first);
    std::ranges::copy(std::span(archive).subspan(middle), physical.begin() + segment_second);
    const MemorySource physical_zip(physical);
    const std::array central_parts{Range{segment_first, middle}, Range{segment_second, archive.size() - middle}};
    const FragmentSource reconstructed(physical_zip, central_parts);
    const auto reconstructed_hits = SignatureScanner{}.identify(reconstructed, reconstructed.extent());
    check(reconstructed_hits.size() == 1, "Detect reconstructed ZIP64");
    const auto annotation = annotate_detection(reconstructed, reconstructed_hits.front());
    const auto directory = std::ranges::find(annotation.children, "Central directory", &HexAnnotation::label);
    check(directory != annotation.children.end() && directory->source_extents == std::vector<FragmentExtent>{
        {{central.offset, middle - central.offset}, {segment_first + central.offset, middle - central.offset}},
        {{middle, central.offset + central.length - middle}, {segment_second, central.offset + central.length - middle}}},
        "Project the ZIP64 directory across physical fragments");
}

void test_pronom_catalog(const std::filesystem::path& directory) {
    const PronomCatalog catalog(directory);
    check(catalog.version().binary == 125 && catalog.version().container == 38, "Official PRONOM versions");
    check(catalog.version().binary_sha256 == "c7c328dd0e131947667e9b94294c5d47e0b6ec8ec3040b7fd542ac605ecc6ec5"
        && catalog.version().container_sha256 == "4917911c9b576fca31ecea818e1d58e770063ad1b6335124890908780dd1b8df",
        "Unmodified official PRONOM snapshots");
    check(catalog.formats().size() == 2571, "Full PRONOM format metadata");
    const auto formats = catalog.by_extension(".DOCX");
    check(std::ranges::any_of(formats, [](const auto& f) { return f.puid == "fmt/412" && f.has_container_signature; }),
        "PRONOM container signature and extension lookup");
    const auto png = catalog.lookup("fmt/11");
    check(png && png->has_binary_signature && !catalog.lookup("fmt/99999999"),
        "PRONOM PUID lookup");
}

void test_droid(const std::filesystem::path& directory, const DroidRuntime& runtime) {
    const PronomCatalog catalog(directory);
    const auto png = png_fixture();
    const MemorySource image(png);
    const auto png_report = catalog.identify(image, image.extent(), runtime);
    check(!png_report.extension_used && png_report.matches.size() == 1
        && png_report.matches[0].mime_type == "image/png", "DROID binary identification without extension");
    const std::array contents{
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "</Types>"sv,
        "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"/>"sv,
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"/>"sv};
    const auto docx = zip_fixture({"[Content_Types].xml", "word/document.xml", "_rels/.rels"},
        false, false, false, contents);
    const MemorySource document(docx);
    const auto document_report = catalog.identify(document, document.extent(), runtime);
    check(!document_report.extension_used && document_report.matches.size() == 1
        && document_report.matches[0].puid == "fmt/412", "DROID container identification without extension");
    const Bytes unknown{0x1b, 0, 1, 2};
    const MemorySource no_signature(unknown);
    check(catalog.identify(no_signature, no_signature.extent(), runtime).matches.empty(), "DROID unknown input");
    expect(ErrorCode::timeout, [&] {
        (void)catalog.identify(image, image.extent(), runtime, {.backend_timeout = std::chrono::milliseconds(1)});
    });
}

Bytes pdf_fixture() {
    const std::vector<std::string> objects{
        "<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << /Names [(payload) 3 0 R] >> >> >>",
        "<< /Type /Pages /Count 0 /Kids [] >>",
        "<< /Type /Filespec /F (payload.txt) /EF << /F 4 0 R >> >>",
        std::string("<< /Type /EmbeddedFile /Subtype /text#2Fplain /Params << /Size 3 >> "
            "/Filter /FlateDecode /Length 11 >>\nstream\n") +
            std::string("\x78\x9c\x4b\x4c\x4a\x06\x00\x02\x4d\x01\x27", 11) + "\nendstream",
    };
    std::ostringstream pdf;
    pdf << "%PDF-1.7\n";
    std::vector<std::streamoff> offsets;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        offsets.push_back(pdf.tellp());
        pdf << i + 1 << " 0 obj\n" << objects[i] << "\nendobj\n";
    }
    const auto cross_reference = pdf.tellp();
    pdf << "xref\n0 " << offsets.size() + 1 << "\n0000000000 65535 f \n";
    for (auto offset : offsets) pdf << std::setw(10) << std::setfill('0') << offset << " 00000 n \n";
    pdf << "trailer\n<< /Size " << offsets.size() + 1 << " /Root 1 0 R >>\nstartxref\n"
        << cross_reference << "\n%%EOF\n";
    const auto data = pdf.str();
    return {data.begin(), data.end()};
}

void test_optional_formats() {
    const auto pdf_bytes = pdf_fixture();
    const MemorySource pdf(pdf_bytes);
    if (pdf_available()) {
        const auto info = inspect_pdf(pdf, pdf.extent());
        check(info.version == "1.7" && !info.encrypted && info.attachments.size() == 1,
            "PDF attachment inventory");
        const auto& attachment = info.attachments.front();
        check(attachment.filename == "payload.txt" && attachment.declared_size == 3 && attachment.object == 4,
            "PDF attachment metadata");
        check(read_pdf_attachment(pdf, pdf.extent(), attachment.key) == Bytes{'a','b','c'},
            "PDF attachment extraction");
        PdfOptions options;
        options.max_attachment_bytes = 2;
        expect(ErrorCode::limit_exceeded, [&] { (void)read_pdf_attachment(pdf, pdf.extent(), attachment.key, options); });
    } else {
        expect(ErrorCode::unsupported, [&] { (void)inspect_pdf(pdf, pdf.extent()); });
    }

    // A constant mid-gray 8×8 JPEG. Its only coefficient block is all zeros.
    constexpr auto jpeg_hex = "ffd8ffe000104a46494600010100000100010000ffdb004300080606070605080707070909"
        "080a0c140d0c0b0b0c1912130f141d1a1f1e1d1a1c1c20242e2720222c231c1c2837292c30313434341f27393d3832"
        "3c2e333432ffc0000b080008000801011100ffc40014000100000000000000000000000000000000ffc400141001000000"
        "00000000000000000000000000ffda0008010100003f003fffd9"sv;
    const auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    Bytes jpeg_bytes;
    for (std::size_t i = 0; i < jpeg_hex.size(); i += 2) {
        jpeg_bytes.push_back(static_cast<std::uint8_t>((nibble(jpeg_hex[i]) << 4) | nibble(jpeg_hex[i + 1])));
    }
    const MemorySource jpeg(jpeg_bytes);
    if (jpeg_available()) {
        const auto coefficients = read_jpeg_coefficients(jpeg, jpeg.extent());
        check(coefficients.width == 8 && coefficients.height == 8 && coefficients.components.size() == 1
            && coefficients.components[0].blocks.size() == 1, "JPEG DCT layout");
        const auto& component = coefficients.components[0];
        check(component.quantization[0] == 8 && jpeg_coefficient_statistics(component)[0].zeros == 1,
            "JPEG DCT and quantization");
        expect(ErrorCode::limit_exceeded, [&] {
            (void)read_jpeg_coefficients(jpeg, jpeg.extent(), {.max_coefficients = 63});
        });
        expect(ErrorCode::invalid_format, [&] {
            (void)read_jpeg_coefficients(jpeg, {0, jpeg.size() - 3});
        });
    } else {
        expect(ErrorCode::unsupported, [&] { (void)read_jpeg_coefficients(jpeg, jpeg.extent()); });
    }
}

class FixtureAnalyzer final : public Analyzer {
public:
    explicit FixtureAnalyzer(ModelAsset model) : model_(std::move(model)) {}
    std::string_view id() const noexcept override { return "fixture"; }
    AnalysisResult analyze(const AnalysisContext& context) const override {
        if (!context.models || !context.models->find(model_, context.stop)) {
            return {AnalysisStatus::model_required, {}, {model_}};
        }
        return {AnalysisStatus::completed, {{FindingKind::observation, "test", "Asset present",
            context.available, {}}}, {}};
    }

private:
    ModelAsset model_;
};

void test_models() {
    struct TestDirectory {
        std::filesystem::path path = std::filesystem::temp_directory_path()
            / ("CyBinaryLabTest-" + std::to_string(std::random_device{}()));
        TestDirectory() { check(std::filesystem::create_directory(path), "Create test directory"); }
        ~TestDirectory() {
            std::error_code ignored;
            for (const auto& entry : std::filesystem::directory_iterator(path, ignored)) {
                std::filesystem::remove(entry.path(), ignored);
            }
            std::filesystem::remove(path, ignored);
        }
    } directory;
    const ModelAsset model{"https://example.invalid/test", std::string(abc_hash), 3};
    const ModelStore store(directory.path);
    const Bytes bytes{0};
    const MemorySource source(bytes);
    AnalysisPipeline pipeline;
    pipeline.add(std::make_shared<FixtureAnalyzer>(model));
    const AnalysisContext context{source, source.extent(), &store, {}};
    check(pipeline.run(context)[0].result.status == AnalysisStatus::model_required, "Model request");
    for (auto invalid : {"abd", "ab", "abcd"}) {
        expect(ErrorCode::integrity, [&] {
            (void)store.install(model, [invalid](auto, auto) { return std::make_unique<std::istringstream>(invalid); });
        });
        check(std::filesystem::is_empty(directory.path), "Invalid download staging cleanup");
    }
    const auto path = store.install(model, [](auto, auto) { return std::make_unique<std::istringstream>("abc"); });
    check(store.find(model) == path && store.install(model, {}) == path, "Verified cached model reuse");
    check(pipeline.run(context)[0].result.findings[0].bytes == source.extent(), "Analyzer consumes external asset");
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 5 && std::string_view(argv[1]) == "--droid") {
            test_droid(argv[2], {std::filesystem::absolute(argv[3]), std::filesystem::absolute(argv[4]), {}});
            return 0;
        }
        check(argc == 2, "Pass the official PRONOM catalog directory");
        test_pronom_catalog(argv[1]);
        test_sources();
        test_carving();
        test_formats();
        test_zip64();
        test_streamed_zip_entry();
        test_fragments();
        test_samples();
        test_optional_formats();
        test_models();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
