#include <cybinarylab/pdf.hpp>

#include "detail.hpp"

#ifdef CYBINARYLAB_HAS_QPDF
#include <qpdf/Pipeline.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFEFStreamObjectHelper.hh>
#include <qpdf/QPDFEmbeddedFileDocumentHelper.hh>
#include <qpdf/QPDFFileSpecObjectHelper.hh>
#endif

namespace cybinarylab {

bool pdf_available() noexcept {
#ifdef CYBINARYLAB_HAS_QPDF
    return true;
#else
    return false;
#endif
}

#ifdef CYBINARYLAB_HAS_QPDF
namespace {

using namespace detail;

template<class Inspect>
auto with_document(const ByteSource& source, Range available, const PdfOptions& options,
    std::stop_token stop, Inspect inspect) {
    check_stop(stop);
    require(options.password.find('\0') == std::string::npos,
        ErrorCode::invalid_argument, "PDF password contains a null byte");
    const auto encoded = read_bytes(source, available, options.max_document_bytes);
    require(!encoded.empty(), ErrorCode::truncated, "Empty PDF input");
    QPDF pdf;
    pdf.setSuppressWarnings(true);
    pdf.setAttemptRecovery(false);
    try {
        pdf.processMemoryFile("CyBinaryLab PDF source", reinterpret_cast<const char*>(encoded.data()),
            encoded.size(), options.password.empty() ? nullptr : options.password.c_str());
        check_stop(stop);
        QPDFEmbeddedFileDocumentHelper attachments(pdf);
        return inspect(pdf, attachments);
    } catch (const QPDFExc& error) {
        const auto code = error.getErrorCode() == qpdf_e_password ? ErrorCode::password_required : ErrorCode::invalid_format;
        throw Error(code, error.what());
    }
}

class AttachmentBuffer final : public Pipeline {
public:
    AttachmentBuffer(Offset limit, std::stop_token stop)
        : Pipeline("CyBinaryLab attachment output", nullptr), limit_(limit), stop_(stop) {}

    void write(const unsigned char* data, std::size_t size) override {
        check_stop(stop_);
        if (size > limit_ - bytes.size() || size > bytes.max_size() - bytes.size()) {
            exceeded_limit = true;
            throw Error(ErrorCode::limit_exceeded, "Decoded PDF attachment exceeded size limit");
        }
        if (size > 0) bytes.insert(bytes.end(), data, data + size);
    }

    void finish() override {}
    Bytes bytes;
    bool exceeded_limit{};

private:
    Offset limit_;
    std::stop_token stop_;
};

} // namespace

PdfInfo inspect_pdf(const ByteSource& source, Range available, const PdfOptions& options, std::stop_token stop) {
    return with_document(source, available, options, stop, [&](auto& pdf, auto& attachments) {
        PdfInfo result{pdf.getPDFVersion(), pdf.isEncrypted(), {}};
        const auto files = attachments.getEmbeddedFiles();
        detail::require(files.size() <= options.max_attachments, ErrorCode::limit_exceeded,
            "PDF attachment count exceeded limit");
        for (const auto& [key, spec] : files) {
            detail::check_stop(stop);
            auto stream = spec->getEmbeddedFileStream();
            detail::require(stream.isStream(), ErrorCode::invalid_format, "Missing PDF attachment stream");
            std::optional<Offset> length;
            auto params = stream.getDict().getKey("/Params");
            if (params.isDictionary()) {
                auto declared = params.getKey("/Size");
                if (declared.isInteger() && declared.getIntValue() >= 0) {
                    length = static_cast<Offset>(declared.getIntValue());
                }
            }
            QPDFEFStreamObjectHelper embedded(stream);
            result.attachments.push_back({key, spec->getFilename(), embedded.getSubtype(), length,
                stream.getObjectID(), stream.getGeneration()});
        }
        return result;
    });
}

Bytes read_pdf_attachment(const ByteSource& source, Range available, std::string_view key,
    const PdfOptions& options, std::stop_token stop) {
    return with_document(source, available, options, stop, [&](auto&, auto& attachments) {
        auto spec = attachments.getEmbeddedFile(std::string(key));
        detail::require(static_cast<bool>(spec), ErrorCode::invalid_argument, "Unknown PDF attachment key");
        auto stream = spec->getEmbeddedFileStream();
        detail::require(stream.isStream(), ErrorCode::invalid_format, "Missing PDF attachment stream");
        AttachmentBuffer buffer(options.max_attachment_bytes, stop);
        bool filtering = false;
        const auto success = stream.pipeStreamData(&buffer, &filtering, 0, qpdf_dl_specialized, true);
        detail::check_stop(stop);
        detail::require(!buffer.exceeded_limit, ErrorCode::limit_exceeded,
            "Decoded PDF attachment exceeded size limit");
        auto filter = stream.getDict().getKey("/Filter");
        detail::require(filter.isNull() || (filter.isArray() && filter.getArrayNItems() == 0) || filtering,
            ErrorCode::unsupported, "PDF attachment uses an unsupported filter");
        detail::require(success, ErrorCode::invalid_format, "Could not decode PDF attachment stream");
        return std::move(buffer.bytes);
    });
}
#else
PdfInfo inspect_pdf(const ByteSource&, Range, const PdfOptions&, std::stop_token) {
    throw Error(ErrorCode::unsupported, "PDF attachments require CYBINARYLAB_WITH_QPDF");
}

Bytes read_pdf_attachment(const ByteSource&, Range, std::string_view, const PdfOptions&, std::stop_token) {
    throw Error(ErrorCode::unsupported, "PDF attachments require CYBINARYLAB_WITH_QPDF");
}
#endif

} // namespace cybinarylab
