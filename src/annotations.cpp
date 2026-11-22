#include <cybinarylab/hex.hpp>

#include "detail.hpp"

namespace cybinarylab {
namespace {

using namespace detail;

Offset end(Range range) { return range.offset + range.length; }

HexAnnotation node(Range range, AnnotationKind kind, std::string label) {
    return {range, kind, std::move(label), {}, {}};
}

std::string display_label(std::string_view bytes) {
    constexpr std::string_view hex = "0123456789ABCDEF";
    constexpr std::size_t limit = 96;
    std::string label;
    for (const auto c : bytes.substr(0, limit)) {
        const auto byte = static_cast<std::uint8_t>(c);
        if (byte >= 0x20 && byte < 0x7f && byte != '\\') {
            label.push_back(c);
        } else {
            label += "\\x";
            label.push_back(hex[byte >> 4]);
            label.push_back(hex[byte & 0xf]);
        }
    }
    if (bytes.size() > limit) label += "...";
    return label;
}

void field(HexAnnotation& parent, Range range, std::string label) {
    parent.children.push_back(node(range, AnnotationKind::field, std::move(label)));
}

void data(HexAnnotation& parent, Range range, std::string label) {
    if (range.length > 0) parent.children.push_back(node(range, AnnotationKind::data, std::move(label)));
}

HexAnnotation png_annotations(const PngInfo& info, std::stop_token stop) {
    auto result = node(info.bytes, AnnotationKind::artifact, "PNG");
    for (const auto& chunk : info.chunks) {
        check_stop(stop);
        auto record = node(chunk.record, AnnotationKind::record, display_label(chunk.type));
        field(record, {chunk.record.offset, 4}, "Length");
        field(record, {chunk.record.offset + 4, 4}, "Chunk type");
        if (chunk.type == "IHDR") {
            field(record, {chunk.data.offset, 4}, "Width");
            field(record, {chunk.data.offset + 4, 4}, "Height");
            field(record, {chunk.data.offset + 8, 1}, "Bit depth");
            field(record, {chunk.data.offset + 9, 1}, "Color type");
            field(record, {chunk.data.offset + 10, 1}, "Compression method");
            field(record, {chunk.data.offset + 11, 1}, "Filter method");
            field(record, {chunk.data.offset + 12, 1}, "Interlace method");
        } else {
            data(record, chunk.data, "Chunk data");
        }
        field(record, {end(chunk.record) - 4, 4}, "CRC-32");
        result.children.push_back(std::move(record));
    }
    return result;
}

HexAnnotation bmp_annotations(const BmpInfo& info) {
    auto result = node(info.bytes, AnnotationKind::artifact, "BMP");
    const auto offset = info.bytes.offset;
    auto file_header = node({offset, 14}, AnnotationKind::record, "BMP file header");
    field(file_header, {offset + 2, 4}, "Declared file size");
    field(file_header, {offset + 10, 4}, "Pixel offset");
    result.children.push_back(std::move(file_header));
    auto metadata = node({offset + 14, info.pixels.offset - offset - 14}, AnnotationKind::record,
        "DIB header and tables");
    field(metadata, {offset + 14, 4}, "DIB header size");
    field(metadata, {offset + 18, 4}, "Width");
    field(metadata, {offset + 22, 4}, "Height");
    field(metadata, {offset + 28, 2}, "Bits per pixel");
    result.children.push_back(std::move(metadata));
    data(result, info.pixels, "Pixel array");
    return result;
}

HexAnnotation wave_annotations(const WaveInfo& info, std::stop_token stop) {
    auto result = node(info.bytes, AnnotationKind::artifact, "WAV");
    auto header = node({info.bytes.offset, 12}, AnnotationKind::record, "RIFF/WAVE header");
    field(header, {info.bytes.offset + 4, 4}, "RIFF size");
    field(header, {info.bytes.offset + 8, 4}, "FourCC WAVE");
    result.children.push_back(std::move(header));
    for (const auto& chunk : info.chunks) {
        check_stop(stop);
        auto record = node(chunk.record, AnnotationKind::record, display_label(chunk.type));
        field(record, {chunk.record.offset, 4}, "Chunk type");
        field(record, {chunk.record.offset + 4, 4}, "Chunk length");
        if (chunk.type == "fmt ") {
            field(record, {chunk.data.offset, 2}, "Codec");
            field(record, {chunk.data.offset + 2, 2}, "Channel count");
            field(record, {chunk.data.offset + 4, 4}, "Sample rate");
            field(record, {chunk.data.offset + 8, 4}, "Byte rate");
            field(record, {chunk.data.offset + 12, 2}, "Block alignment");
            field(record, {chunk.data.offset + 14, 2}, "Bits per sample");
            data(record, {chunk.data.offset + 16, chunk.data.length - 16}, "Extended format data");
        } else {
            data(record, chunk.data, chunk.type == "data" ? "Audio samples" : "Chunk data");
        }
        if (end(chunk.data) < end(chunk.record)) {
            field(record, {end(chunk.data), end(chunk.record) - end(chunk.data)}, "Alignment padding");
        }
        result.children.push_back(std::move(record));
    }
    return result;
}

HexAnnotation zip_annotations(const ZipInfo& info, std::stop_token stop) {
    auto result = node(info.bytes, AnnotationKind::artifact, info.zip64 ? "ZIP64" : "ZIP");
    auto directory = node(info.central_directory, AnnotationKind::record, "Central directory");
    for (const auto& entry : info.entries) {
        check_stop(stop);
        const auto name = display_label(entry.name);
        auto local = node(entry.local_record, AnnotationKind::record, "ZIP member " + name);
        local.children.push_back(node({entry.local_record.offset, entry.compressed.offset - entry.local_record.offset},
            AnnotationKind::record, "Local file header"));
        data(local, entry.compressed, "Encoded member data");
        if (end(entry.compressed) < end(entry.local_record)) {
            local.children.push_back(node({end(entry.compressed), end(entry.local_record) - end(entry.compressed)},
                AnnotationKind::record, "Data descriptor"));
        }
        result.children.push_back(std::move(local));
        auto central = node(entry.central_record, AnnotationKind::record, name);
        const auto offset = entry.central_record.offset;
        field(central, {offset + 8, 2}, "Flags");
        field(central, {offset + 10, 2}, "Compression method");
        field(central, {offset + 16, 4}, "CRC-32");
        field(central, {offset + 20, 4}, "Compressed size field");
        field(central, {offset + 24, 4}, "Uncompressed size field");
        field(central, {offset + 42, 4}, "Local header offset field");
        directory.children.push_back(std::move(central));
    }
    std::ranges::sort(result.children, {}, [](const HexAnnotation& item) { return item.bytes.offset; });
    result.children.push_back(std::move(directory));
    if (end(info.central_directory) < info.end_record.offset) {
        result.children.push_back(node({end(info.central_directory), info.end_record.offset - end(info.central_directory)},
            AnnotationKind::record, "ZIP64 end record and locator"));
    }
    auto eocd = node(info.end_record, AnnotationKind::record, "End of central directory");
    field(eocd, {info.end_record.offset + 10, 2}, "Total entries field");
    field(eocd, {info.end_record.offset + 12, 4}, "Central directory size field");
    field(eocd, {info.end_record.offset + 16, 4}, "Central directory offset field");
    data(eocd, {info.end_record.offset + 22, info.end_record.length - 22}, "Archive comment");
    result.children.push_back(std::move(eocd));
    return result;
}

void insert_signature(HexAnnotation& parent, Range range) {
    for (auto& child : parent.children) {
        if (child.bytes.contains(range)) {
            insert_signature(child, range);
            return;
        }
    }
    const auto position = std::ranges::lower_bound(parent.children, range.offset, {},
        [](const HexAnnotation& child) { return child.bytes.offset; });
    parent.children.insert(position, node(range, AnnotationKind::signature, "Format signature"));
}

void append_mapping(std::vector<FragmentExtent>& mappings, FragmentExtent entry) {
    if (!mappings.empty() && end(mappings.back().physical) == entry.physical.offset
        && end(mappings.back().logical) == entry.logical.offset) {
        mappings.back().physical.length += entry.physical.length;
        mappings.back().logical.length += entry.logical.length;
    } else {
        mappings.push_back(entry);
    }
}

void project_tree(const ByteSource& source, HexAnnotation& root, unsigned depth, std::stop_token stop) {
    check_stop(stop);
    require(depth < 64, ErrorCode::limit_exceeded, "Annotation tree exceeds the nesting limit");
    root.source_extents = map_source_ranges(source, root.bytes, stop);
    for (auto& child : root.children) {
        require(root.bytes.contains(child.bytes), ErrorCode::invalid_argument,
            "Annotation child lies outside its parent");
        project_tree(source, child, depth + 1, stop);
    }
}

} // namespace

std::vector<FragmentExtent> map_source_ranges(const ByteSource& source, Range range, std::stop_token stop) {
    check_range(source, range);
    check_stop(stop);
    if (range.length == 0) return {};
    std::vector<FragmentExtent> mappings{{range, range}};
    const auto* current = &source;
    for (;;) {
        check_stop(stop);
        if (const auto* slice = dynamic_cast<const SliceSource*>(current)) {
            const auto start = slice->parent_range().offset;
            for (auto& part : mappings) {
                check_stop(stop);
                part.physical.offset += start;
            }
            current = &slice->parent();
        } else if (const auto* fragments = dynamic_cast<const FragmentSource*>(current)) {
            std::vector<FragmentExtent> parent_mappings;
            for (const auto& part : mappings) {
                check_stop(stop);
                for (const auto& extent : fragments->map(part.physical)) {
                    const auto logical = part.logical.offset + (extent.logical.offset - part.physical.offset);
                    append_mapping(parent_mappings, {{logical, extent.logical.length}, extent.physical});
                }
            }
            mappings = std::move(parent_mappings);
            current = &fragments->parent();
        } else {
            return mappings;
        }
    }
}

HexAnnotation project_annotations(const ByteSource& source, HexAnnotation annotation, std::stop_token stop) {
    project_tree(source, annotation, 0, stop);
    return annotation;
}

HexAnnotation annotate_detection(const ByteSource& source, const Detection& detection, ParseLimits limits,
    std::stop_token stop) {
    check_stop(stop);
    check_range(source, detection.signature);
    require(detection.signature.length > 0, ErrorCode::invalid_argument, "Detection has no signature range");
    if (detection.verification != Verification::structure || !detection.bytes) {
        return project_annotations(source, node(detection.signature, AnnotationKind::signature,
            display_label(detection.format)), stop);
    }

    const auto bytes = *detection.bytes;
    check_range(source, bytes);
    require(bytes.contains(detection.signature), ErrorCode::invalid_argument, "Signature lies outside its artifact");
    auto annotation = node(bytes, AnnotationKind::artifact, display_label(detection.format));
    if (detection.format == "png") {
        annotation = png_annotations(inspect_png(source, bytes, limits, stop), stop);
    } else if (detection.format == "bmp") {
        annotation = bmp_annotations(inspect_bmp(source, bytes));
    } else if (detection.format == "wav") {
        annotation = wave_annotations(inspect_wave(source, bytes, limits, stop), stop);
    } else if (detection.format == "zip") {
        annotation = zip_annotations(inspect_zip(source, bytes, limits, stop), stop);
    }
    require(annotation.bytes == bytes, ErrorCode::integrity, "Annotation extent differs from the detected artifact");
    insert_signature(annotation, detection.signature);
    return project_annotations(source, std::move(annotation), stop);
}

} // namespace cybinarylab
