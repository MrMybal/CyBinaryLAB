#pragma once

#include <cybinarylab/formats.hpp>

namespace cybinarylab {

struct FragmentExtent {
    Range logical;
    Range physical;
    bool operator==(const FragmentExtent&) const = default;
};

// A read-only view of non-overlapping source extents in reconstructed order.
class CYBINARYLAB_EXPORT FragmentSource final : public ByteSource {
public:
    FragmentSource(const ByteSource& source, std::span<const Range> extents);
    [[nodiscard]] Offset size() const noexcept override;
    void read(Offset offset, std::span<std::uint8_t> destination) const override;
    [[nodiscard]] std::vector<FragmentExtent> map(Range logical) const;
    [[nodiscard]] const ByteSource& parent() const noexcept { return source_; }

private:
    const ByteSource& source_;
    std::vector<FragmentExtent> extents_;
    Offset size_{};
};

enum class FragmentFormat { png, zip, bmp, wav };
enum class FragmentVerification { structure, checksums };

struct FragmentRecovery {
    FragmentFormat format{};
    FragmentVerification verification{};
    Offset size{};
    std::vector<FragmentExtent> extents;
    std::string sha256;
};

struct FragmentOptions {
    ParseLimits parse;
    std::optional<Offset> expected_length;
    std::size_t max_fragments{4};
    std::size_t max_attempts{20'000};
    std::size_t max_results{16};
    std::size_t max_candidates{4096};
    Offset max_reconstructed_bytes{64ull << 20};
    Offset max_examined_bytes{512ull << 20};
    Offset max_decoded_zip_bytes{64ull << 20};
    bool allow_structure_only{};
};

struct FragmentSearch {
    std::vector<FragmentRecovery> recoveries;
    std::size_t attempts{};
    Offset examined_bytes{};
    bool complete{true}; // Exhausted the configured search without hitting a count or work budget.
};

[[nodiscard]] CYBINARYLAB_EXPORT FragmentRecovery validate_fragments(
    const ByteSource& source, FragmentFormat format, std::span<const Range> ordered_extents,
    const FragmentOptions& options = {}, std::stop_token stop = {});

[[nodiscard]] CYBINARYLAB_EXPORT FragmentSearch recover_fragments(
    const ByteSource& source, FragmentFormat format, Range first, std::span<const Range> candidates,
    const FragmentOptions& options = {}, std::stop_token stop = {});

struct FragmentHeader {
    FragmentFormat format{};
    Range block;
};

struct FragmentHeaders {
    std::vector<FragmentHeader> hits;
    bool complete{true};
};

[[nodiscard]] CYBINARYLAB_EXPORT FragmentHeaders find_fragment_headers(
    const ByteSource& source, Range area, Offset block_size, std::size_t max_blocks = 65'536,
    std::stop_token stop = {});

[[nodiscard]] CYBINARYLAB_EXPORT FragmentSearch recover_fragmented_blocks(
    const ByteSource& source, Range area, FragmentHeader header, Offset block_size,
    const FragmentOptions& options = {}, std::stop_token stop = {});

} // namespace cybinarylab
