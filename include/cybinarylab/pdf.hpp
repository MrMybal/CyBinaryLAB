#pragma once

#include <cybinarylab/source.hpp>

#include <optional>
#include <string_view>

namespace cybinarylab {

struct PdfOptions {
    Offset max_document_bytes{128ull * 1024 * 1024};
    Offset max_attachment_bytes{64ull * 1024 * 1024};
    std::size_t max_attachments{4'096};
    std::string password;
};

struct PdfAttachment {
    std::string key;
    std::string filename;
    std::string mime_type;
    std::optional<Offset> declared_size;
    int object{};
    int generation{};
};

struct PdfInfo {
    std::string version;
    bool encrypted{};
    std::vector<PdfAttachment> attachments;
};

[[nodiscard]] CYBINARYLAB_EXPORT bool pdf_available() noexcept;
[[nodiscard]] CYBINARYLAB_EXPORT PdfInfo inspect_pdf(
    const ByteSource& source, Range available, const PdfOptions& options = {}, std::stop_token stop = {});
[[nodiscard]] CYBINARYLAB_EXPORT Bytes read_pdf_attachment(
    const ByteSource& source, Range available, std::string_view key,
    const PdfOptions& options = {}, std::stop_token stop = {});

} // namespace cybinarylab
