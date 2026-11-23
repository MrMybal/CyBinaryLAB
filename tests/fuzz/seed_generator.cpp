// Writes small, structurally valid seed inputs for the fuzz harnesses.
//
// The repository corpus (tests/corpus, tests/fixtures/executable) contains text, PDF, one
// ZIP and executables but no PNG, BMP, WAV, ZIP64, fragmented or diff inputs. libFuzzer cannot
// easily synthesize CRC-protected chunks, so this tool builds them deterministically.
// Usage: cybinarylab_fuzz_seed_generator <output-directory>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Bytes = std::vector<std::uint8_t>;
using namespace std::string_view_literals;

void append(Bytes& bytes, std::string_view text) { bytes.insert(bytes.end(), text.begin(), text.end()); }
void append(Bytes& bytes, const Bytes& more) { bytes.insert(bytes.end(), more.begin(), more.end()); }

void le(Bytes& bytes, std::uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void be(Bytes& bytes, std::uint32_t value) {
    for (unsigned i = 4; i != 0; --i) bytes.push_back(static_cast<std::uint8_t>(value >> (8 * (i - 1))));
}

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

std::uint32_t crc32(const Bytes& bytes) { return crc32(bytes.data(), bytes.size()); }

// DEFLATE stream made of stored blocks.
Bytes deflate_stored(const Bytes& plain) {
    Bytes out;
    std::size_t position = 0;
    do {
        const auto length = std::min<std::size_t>(plain.size() - position, 65535);
        const bool last = position + length == plain.size();
        out.push_back(last ? 1 : 0);
        le(out, length, 2);
        le(out, ~length & 0xffffu, 2);
        out.insert(out.end(), plain.begin() + static_cast<std::ptrdiff_t>(position),
            plain.begin() + static_cast<std::ptrdiff_t>(position + length));
        position += length;
    } while (position < plain.size());
    return out;
}

Bytes zlib_stored(const Bytes& plain) {
    Bytes out{0x78, 0x01};
    append(out, deflate_stored(plain));
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (const auto byte : plain) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    be(out, (b << 16) | a);
    return out;
}

// ---------------------------------------------------------------------------------------- PNG

void png_chunk(Bytes& png, std::string_view type, const Bytes& payload) {
    be(png, static_cast<std::uint32_t>(payload.size()));
    const auto start = png.size();
    append(png, type);
    append(png, payload);
    be(png, crc32(png.data() + start, png.size() - start));
}

Bytes png_header(std::uint32_t width, std::uint32_t height, std::uint8_t depth, std::uint8_t color,
    std::uint8_t interlace) {
    Bytes ihdr;
    be(ihdr, width);
    be(ihdr, height);
    ihdr.push_back(depth);
    ihdr.push_back(color);
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(interlace);
    return ihdr;
}

// Builds a PNG whose scanlines cycle through the five filter types.
Bytes png(std::uint32_t width, std::uint32_t height, std::uint8_t depth, std::uint8_t color,
    unsigned samples_per_pixel, bool split_idat = false, bool text = false, bool palette = false,
    std::uint8_t interlace = 0) {
    Bytes out;
    append(out, "\x89PNG\r\n\x1a\n"sv);
    png_chunk(out, "IHDR", png_header(width, height, depth, color, interlace));
    if (text) {
        Bytes t;
        append(t, "Comment"sv);
        t.push_back(0);
        append(t, "fuzz seed"sv);
        png_chunk(out, "tEXt", t);
    }
    if (palette) png_chunk(out, "PLTE", {0, 0, 0, 255, 255, 255, 255, 0, 0, 0, 0, 255});
    const auto row_bytes = (std::size_t{width} * samples_per_pixel * depth + 7) / 8;
    Bytes raw;
    for (std::uint32_t y = 0; y < height; ++y) {
        raw.push_back(static_cast<std::uint8_t>(y % 5));
        for (std::size_t x = 0; x < row_bytes; ++x) raw.push_back(static_cast<std::uint8_t>(x * 37 + y * 11));
    }
    const auto compressed = zlib_stored(raw);
    if (split_idat) {
        const auto half = compressed.size() / 2;
        png_chunk(out, "IDAT", Bytes(compressed.begin(), compressed.begin() + static_cast<std::ptrdiff_t>(half)));
        png_chunk(out, "IDAT", Bytes(compressed.begin() + static_cast<std::ptrdiff_t>(half), compressed.end()));
    } else {
        png_chunk(out, "IDAT", compressed);
    }
    png_chunk(out, "IEND", {});
    return out;
}

// ---------------------------------------------------------------------------------------- BMP

Bytes bmp(std::int32_t width, std::int32_t height, std::uint16_t bits, std::uint32_t dib_size = 40) {
    const auto rows = static_cast<std::uint32_t>(height < 0 ? -height : height);
    const auto stride = ((static_cast<std::uint32_t>(width) * bits + 31) / 32) * 4;
    const auto pixel_offset = 14 + dib_size;
    const auto file_size = pixel_offset + stride * rows;
    Bytes out;
    append(out, "BM"sv);
    le(out, file_size, 4);
    le(out, 0, 4);
    le(out, pixel_offset, 4);
    le(out, dib_size, 4);
    le(out, static_cast<std::uint32_t>(width), 4);
    le(out, static_cast<std::uint32_t>(height), 4);
    le(out, 1, 2);
    le(out, bits, 2);
    le(out, 0, 4);                // BI_RGB
    le(out, stride * rows, 4);
    le(out, 2835, 4);
    le(out, 2835, 4);
    le(out, 0, 4);
    le(out, 0, 4);
    out.resize(pixel_offset, 0);
    for (std::uint32_t i = 0; i < stride * rows; ++i) out.push_back(static_cast<std::uint8_t>(i * 29 + 3));
    return out;
}

// ---------------------------------------------------------------------------------------- WAV

Bytes wav(std::uint16_t codec, std::uint16_t channels, std::uint16_t bits, std::uint32_t frames,
    bool odd_chunk = false, bool extended_fmt = false) {
    const std::uint16_t align = static_cast<std::uint16_t>(channels * ((bits + 7) / 8));
    Bytes body;
    append(body, "WAVE"sv);
    append(body, "fmt "sv);
    le(body, extended_fmt ? 18 : 16, 4);
    le(body, codec, 2);
    le(body, channels, 2);
    le(body, 8000, 4);
    le(body, 8000u * align, 4);
    le(body, align, 2);
    le(body, bits, 2);
    if (extended_fmt) le(body, 0, 2);
    if (odd_chunk) {
        append(body, "LIST"sv);
        le(body, 5, 4);
        append(body, "INFOx"sv);
        body.push_back(0); // RIFF padding byte
    }
    append(body, "data"sv);
    const auto data_size = frames * align;
    le(body, data_size, 4);
    for (std::uint32_t i = 0; i < data_size; ++i) body.push_back(static_cast<std::uint8_t>(i * 13 + 7));
    Bytes out;
    append(out, "RIFF"sv);
    le(out, body.size(), 4);
    append(out, body);
    return out;
}

// ---------------------------------------------------------------------------------------- ZIP

enum class Method { stored, deflate_stored, deflate_fixed };

struct Member {
    std::string name;
    std::string content;
    Method method = Method::stored;
    bool descriptor = false;
    bool zip64 = false;
};

struct ZipOptions {
    std::string prefix;
    std::string comment;
    bool zip64_end = false;
};

Bytes zip(const std::vector<Member>& members, const ZipOptions& options = {}) {
    Bytes out;
    append(out, options.prefix);
    const auto archive_start = out.size();
    Bytes directory;
    for (const auto& member : members) {
        const Bytes plain(member.content.begin(), member.content.end());
        Bytes packed;
        std::uint16_t method = 0;
        switch (member.method) {
        case Method::stored: packed = plain; break;
        case Method::deflate_stored: packed = deflate_stored(plain); method = 8; break;
        case Method::deflate_fixed: packed = {0x4b, 0x4c, 0x4a, 0x06, 0}; method = 8; break; // "abc"
        }
        const auto plain_size = member.method == Method::deflate_fixed ? 3u : static_cast<std::uint32_t>(plain.size());
        const auto crc = member.method == Method::deflate_fixed ? crc32(reinterpret_cast<const std::uint8_t*>("abc"), 3)
                                                                 : crc32(plain);
        const auto packed_size = static_cast<std::uint32_t>(packed.size());
        const auto local_offset = static_cast<std::uint32_t>(out.size() - archive_start);
        const std::uint16_t flags = member.descriptor ? 8 : 0;
        const std::uint16_t version = member.zip64 ? 45 : 20;

        append(out, "PK\x03\x04"sv);
        le(out, version, 2);
        le(out, flags, 2);
        le(out, method, 2);
        le(out, 0x5a21, 4); // DOS time/date
        le(out, member.descriptor ? 0 : crc, 4);
        if (member.zip64) {
            le(out, 0xffffffffu, 4);
            le(out, 0xffffffffu, 4);
        } else {
            le(out, member.descriptor ? 0 : packed_size, 4);
            le(out, member.descriptor ? 0 : plain_size, 4);
        }
        le(out, member.name.size(), 2);
        le(out, member.zip64 ? 20 : 0, 2);
        append(out, member.name);
        if (member.zip64) {
            le(out, 1, 2);
            le(out, 16, 2);
            le(out, member.descriptor ? 0 : plain_size, 8);
            le(out, member.descriptor ? 0 : packed_size, 8);
        }
        append(out, packed);
        if (member.descriptor) {
            append(out, "PK\x07\x08"sv);
            le(out, crc, 4);
            le(out, packed_size, member.zip64 ? 8 : 4);
            le(out, plain_size, member.zip64 ? 8 : 4);
        }

        append(directory, "PK\x01\x02"sv);
        le(directory, version, 2);
        le(directory, version, 2);
        le(directory, flags, 2);
        le(directory, method, 2);
        le(directory, 0x5a21, 4);
        le(directory, crc, 4);
        le(directory, member.zip64 ? 0xffffffffu : packed_size, 4);
        le(directory, member.zip64 ? 0xffffffffu : plain_size, 4);
        le(directory, member.name.size(), 2);
        le(directory, member.zip64 ? 28 : 0, 2);
        le(directory, 0, 2); // comment
        le(directory, 0, 2); // disk
        le(directory, 0, 2); // internal attributes
        le(directory, 0, 4); // external attributes
        le(directory, member.zip64 ? 0xffffffffu : local_offset, 4);
        append(directory, member.name);
        if (member.zip64) {
            le(directory, 1, 2);
            le(directory, 24, 2);
            le(directory, plain_size, 8);
            le(directory, packed_size, 8);
            le(directory, local_offset, 8);
        }
    }
    const auto directory_offset = out.size() - archive_start;
    append(out, directory);
    if (options.zip64_end) {
        const auto record_offset = out.size() - archive_start;
        append(out, "PK\x06\x06"sv);
        le(out, 44, 8);
        le(out, 45, 2);
        le(out, 45, 2);
        le(out, 0, 4);
        le(out, 0, 4);
        le(out, members.size(), 8);
        le(out, members.size(), 8);
        le(out, directory.size(), 8);
        le(out, directory_offset, 8);
        append(out, "PK\x06\x07"sv);
        le(out, 0, 4);
        le(out, record_offset, 8);
        le(out, 1, 4);
    }
    append(out, "PK\x05\x06"sv);
    le(out, 0, 2);
    le(out, 0, 2);
    le(out, options.zip64_end ? 0xffff : members.size(), 2);
    le(out, options.zip64_end ? 0xffff : members.size(), 2);
    le(out, options.zip64_end ? 0xffffffffu : directory.size(), 4);
    le(out, options.zip64_end ? 0xffffffffu : directory_offset, 4);
    le(out, options.comment.size(), 2);
    append(out, options.comment);
    return out;
}

// ------------------------------------------------------------------------------- fragmentation

// Splits content into blocks and interleaves noise blocks; the last byte is the harness selector.
Bytes fragmented(const Bytes& content, std::size_t block, std::uint8_t selector) {
    std::vector<Bytes> blocks;
    for (std::size_t i = 0; i < content.size(); i += block) {
        Bytes part(content.begin() + static_cast<std::ptrdiff_t>(i),
            content.begin() + static_cast<std::ptrdiff_t>(std::min(content.size(), i + block)));
        part.resize(block, 0);
        blocks.push_back(std::move(part));
    }
    const Bytes noise(block, 0x55);
    Bytes out;
    append(out, blocks.front());
    append(out, noise);
    for (std::size_t i = 1; i < blocks.size(); ++i) append(out, blocks[i]);
    append(out, noise);
    out.back() = selector;
    return out;
}

Bytes with_selector(Bytes bytes, std::uint8_t selector) {
    bytes.push_back(selector);
    return bytes;
}

Bytes text(std::string_view value) { return Bytes(value.begin(), value.end()); }

Bytes concat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const auto& part : parts) append(out, part);
    return out;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <output-directory>\n", argv[0]);
        return 2;
    }
    const std::filesystem::path directory(argv[1]);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        std::fprintf(stderr, "error: cannot create %s\n", directory.string().c_str());
        return 1;
    }
    std::size_t written = 0;
    const auto write = [&](const std::string& name, const Bytes& bytes) {
        std::ofstream stream(directory / name, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!stream) {
            std::fprintf(stderr, "error: cannot write %s\n", name.c_str());
            std::exit(1);
        }
        ++written;
    };

    // Images and audio.
    const auto png_gray = png(8, 5, 8, 0, 1);
    const auto png_rgb = png(4, 6, 8, 2, 3, false, true);
    const auto png_rgba = png(3, 3, 8, 6, 4, true);
    write("png-gray8.png", png_gray);
    write("png-rgb8-text.png", png_rgb);
    write("png-rgba8-split-idat.png", png_rgba);
    write("png-gray-alpha8.png", png(5, 2, 8, 4, 2));
    write("png-indexed2-palette.png", png(6, 2, 2, 3, 1, false, false, true));
    write("png-gray16.png", png(2, 2, 16, 0, 1));
    write("png-interlaced.png", png(4, 4, 8, 0, 1, false, false, false, 1));
    const auto bmp24 = bmp(3, 2, 24);
    write("bmp-24-bottom-up.bmp", bmp24);
    write("bmp-32-top-down.bmp", bmp(2, -3, 32));
    write("bmp-24-v4-header.bmp", bmp(5, 1, 24, 108));
    const auto wav8 = wav(1, 1, 8, 32);
    write("wav-pcm8-mono.wav", wav8);
    write("wav-pcm16-stereo-list.wav", wav(1, 2, 16, 12, true));
    write("wav-float32-extended.wav", wav(3, 1, 32, 4, false, true));

    // ZIP and ZIP64.
    const auto zip_basic = zip({{"a.txt", "hello"}, {"dir/b.bin", std::string(40, 'x'), Method::deflate_stored}});
    write("zip-stored-deflate.zip", zip_basic);
    write("zip-fixed-huffman.zip", zip({{"abc", "abc", Method::deflate_fixed}}));
    write("zip-descriptor.zip", zip({{"d.txt", "descriptor", Method::deflate_stored, true}}, {"", "comment", false}));
    write("zip-empty-archive.zip", zip({}));
    write("zip-office-hint.zip", zip({{"[Content_Types].xml", "<Types/>"}, {"_rels/.rels", "<Relationships/>"},
        {"word/document.xml", "<w:document/>"}}));
    write("zip64-extra.zip", zip({{"z64.txt", "zip64 member", Method::stored, false, true}}, {"", "", true}));
    write("zip64-descriptor.zip", zip({{"z64d.txt", "zip64 streamed", Method::deflate_stored, true, true}}, {"", "", true}));
    write("zip-embedded-prefix.bin", zip({{"e.txt", "embedded"}}, {"SFX-STUB-PREFIX-", "", false}));

    // Carving: several artifacts and signatures inside one evidence blob.
    write("scan-composite.bin", concat({text("JUNKJUNK"), png_gray, text("...."), bmp24, wav8, zip_basic,
        text("%PDF-1.4\n"), Bytes{0xff, 0xd8, 0xff, 0xe0}, text("GIF89a"), Bytes{0x1f, 0x8b, 0x08, 0},
        text("XXXX"), Bytes{0xca, 0xfe, 0xba, 0xbe}, text("MZ"), Bytes(62, 0), text("tail\x01")}));

    // Fragmented artifacts: 64-byte blocks (selector bits 0-1 = 2), structure-only for BMP/WAV.
    write("fragments-png.bin", fragmented(png_gray, 64, 0x02));
    write("fragments-zip.bin", fragmented(zip({{"f.txt", "fragmented zip"}}), 64, 0x02));
    write("fragments-bmp.bin", fragmented(bmp(8, 4, 24), 64, 0x06));
    write("fragments-wav.bin", fragmented(wav(1, 1, 8, 90), 64, 0x06));

    // Hex search: textual pattern line, then the haystack.
    write("hex-png-wildcards.txt", concat({text("89 50 4E 47 ?? ?A 1a 0A\n"), png_gray}));
    write("hex-zip-nibbles.txt", concat({text("50 4b ?3 0?\n"), zip_basic}));
    write("hex-all-wildcards.txt", concat({text("?? ?? ?? ??\n"), text("abcdefghijklmnop")}));
    write("hex-whitespace.txt", concat({text("\t41 41\r\n"), text("AAAAAAAAAA")}));
    write("hex-binary-pattern.bin", concat({Bytes{2, 0x50, 0xff, 0x4b, 0xf0}, zip_basic}));

    // Text decoding.
    write("text-utf8-mixed.txt", text("caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80 \xc0\xaf \xed\xa0\x80 \xf4\x90\x80\x80 \xe2\x82"));
    write("text-utf16le-surrogates.txt", Bytes{0xff, 0xfe, 'h', 0, 'i', 0, 0x3d, 0xd8, 0x00, 0xde, 0x00, 0xd8, 'x', 0, 0x00, 0xdc, 'y'});
    write("text-utf16be.txt", Bytes{0xfe, 0xff, 0, 'o', 0, 'k', 0xd8, 0x3d, 0xde, 0x00, 0xdc, 0x00});

    // Binary diff: [split, lookahead, anchor|hunks] + left + right.
    const auto base = text("The quick brown fox jumps over the lazy dog. 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ.");
    auto changed = base;
    changed.insert(changed.begin() + 10, {'+', '+', '+'});
    changed[50] = '#';
    changed.erase(changed.begin() + 70, changed.begin() + 74);
    write("diff-insert-replace-delete.bin", concat({Bytes{0x80, 0x10, 0x34}, base, changed}));
    write("diff-identical.bin", concat({Bytes{0x80, 0xff, 0x07}, base, base}));
    write("diff-disjoint.bin", concat({Bytes{0x40, 0x01, 0xf0}, text("aaaaaaaaaaaaaaaa"), text("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")}));

    // Selector variants of existing seeds for harnesses that read the last byte.
    write("samples-png-rgb-selector.bin", with_selector(png_rgb, 0x37));

    // Volumes: a 64-sector FAT12 volume, alone and behind an MBR partition.
    Bytes fat(64 * 512);
    {
        const auto put16 = [&](std::size_t at, std::uint16_t value) {
            fat[at] = static_cast<std::uint8_t>(value);
            fat[at + 1] = static_cast<std::uint8_t>(value >> 8);
        };
        const auto put32 = [&](std::size_t at, std::uint32_t value) {
            for (int i = 0; i < 4; ++i) fat[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (8 * i));
        };
        fat[0] = 0xeb;
        fat[1] = 0x3c;
        fat[2] = 0x90;
        put16(11, 512);
        fat[13] = 1;
        put16(14, 1);
        fat[16] = 2;
        put16(17, 16);
        put16(19, 64);
        fat[21] = 0xf8;
        put16(22, 1);
        std::memcpy(fat.data() + 54, "FAT12   ", 8);
        fat[510] = 0x55;
        fat[511] = 0xaa;
        for (std::size_t copy = 0; copy < 2; ++copy) {
            auto* table = fat.data() + 512 * (1 + copy);
            // Clusters 0-1 reserved, 2 -> 3 -> end, 4 -> end.
            const std::uint8_t entries[]{0xf8, 0xff, 0xff, 0x03, 0xf0, 0xff, 0xff, 0x0f};
            std::memcpy(table, entries, sizeof(entries));
        }
        const auto entry = [&](std::size_t at, const char* name, std::uint8_t attributes, std::uint16_t cluster, std::uint32_t size) {
            std::memcpy(fat.data() + at, name, 11);
            fat[at + 11] = attributes;
            put16(at + 26, cluster);
            put32(at + 28, size);
        };
        entry(3 * 512, "FILE    TXT", 0x20, 2, 700);
        entry(3 * 512 + 32, "DIR        ", 0x10, 4, 0);
        entry(3 * 512 + 64, "\xe5" "ONE    BIN", 0x20, 5, 9);
        entry(6 * 512, ".          ", 0x10, 4, 0);
        entry(6 * 512 + 32, "INNER   TXT", 0x20, 2, 10);
    }
    write("volume-fat12.img", fat);
    Bytes disk(512);
    disk[446] = 0x80;
    disk[446 + 4] = 0x01;
    disk[446 + 8] = 1;
    disk[446 + 12] = 64;
    disk[510] = 0x55;
    disk[511] = 0xaa;
    write("volume-mbr-fat12.img", concat({disk, fat}));

    // Rules: rule text, a NUL, then the data scanned by it.
    write("rules-text-and-data.bin", concat({text("rule r : t { strings: $a = \"PK\" $b = { 50 4B ?? 0? [0-4] 00 } "
        "condition: $a and #b >= 1 and uint16(0) == 0x4B50 }"), Bytes{0}, zip_basic}));

    std::ofstream(directory / "seeds.stamp") << written << " seeds\n";
    std::printf("Wrote %zu seed files to %s\n", written, directory.string().c_str());
    return 0;
}
