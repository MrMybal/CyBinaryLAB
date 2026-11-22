#include "detail.hpp"

#include <cstdio>

namespace cybinarylab::ui {
namespace {

using namespace detail;

constexpr Offset row_bytes = 16;
constexpr Offset page_bytes = 16 * row_bytes;
constexpr std::array<Offset, 4> value_widths{1, 2, 4, 8};

Offset page_start(Offset offset) { return offset - offset % page_bytes; }

std::optional<Offset> parse_offset(std::string_view value) {
    if (value.starts_with("0x") || value.starts_with("0X")) value.remove_prefix(2);
    Offset offset{};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), offset, 16);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) return std::nullopt;
    return offset;
}

void draw_bytes(Range page, std::span<const std::uint8_t> bytes, HexViewState& state) {
    const cyui::ScopedFont mono(cyui::monoFont());
    const auto count = static_cast<std::size_t>((page.length + row_bytes - 1) / row_bytes);
    const auto byte_width = ImGui::CalcTextSize("00").x + cyui::dp(2);
    const Table table("bytes", {"Offset", "Bytes", "ASCII"}, count, page_bytes / row_bytes);
    table.rows(count, [&](std::size_t row) {
        const auto first = row * row_bytes;
        const auto length = std::min<Offset>(row_bytes, page.length - first);
        column(0, hex(page.offset + first));
        if (ImGui::TableSetColumnIndex(1)) {
            for (Offset index = 0; index < length; ++index) {
                const cyui::ScopedID byte(static_cast<int>(index));
                if (index != 0) ImGui::SameLine(0, cyui::dp(3));
                const auto current = Range{page.offset + first + index, 1};
                const auto selected = state.selection();
                char value[3]{};
                std::snprintf(value, sizeof(value), "%02X", static_cast<unsigned>(bytes[first + index]));
                if (ImGui::Selectable(value, selected && selected->contains(current), 0, ImVec2(byte_width, 0))) {
                    if (selected && ImGui::GetIO().KeyShift) {
                        const auto start = std::min(selected->offset, current.offset);
                        const auto end = std::max(selected->offset + selected->length, current.offset + 1);
                        state.select({start, end - start});
                    } else {
                        state.select(current);
                    }
                }
            }
        }
        std::array<char, row_bytes> ascii{};
        for (Offset index = 0; index < length; ++index) {
            const auto value = bytes[first + index];
            ascii[index] = value >= 0x20 && value <= 0x7e ? static_cast<char>(value) : '.';
        }
        column(2, std::string_view(ascii.data(), static_cast<std::size_t>(length)));
    });
}

void draw_value(const MemorySource& page, Offset relative, int& width_index, int& byte_order) {
    cyui::sectionTitle(message("Value inspector").c_str());
    if (!cyui::beginProperties("values")) return;
    const char* widths[]{"8 bits", "16 bits", "32 bits", "64 bits"};
    const auto little = message("Little endian");
    const auto big = message("Big endian");
    const char* orders[]{little.c_str(), big.c_str()};
    cyui::property(message("Width").c_str());
    cyui::combo("width", &width_index, widths, 4);
    cyui::property(message("Byte order").c_str());
    cyui::combo("order", &byte_order, orders, 2);

    const Range value{relative, value_widths[width_index]};
    if (!page.extent().contains(value)) {
        cyui::property(message("Value").c_str());
        dim("The value extends past the end of the source.");
    } else {
        const auto order = byte_order == 0 ? ByteOrder::little_endian : ByteOrder::big_endian;
        const auto integer = inspect_integer(page, value, order);
        cyui::property(message("Unsigned").c_str());
        text(std::to_string(integer.unsigned_value));
        cyui::property(message("Signed").c_str());
        text(std::to_string(integer.signed_value));
        if (value.length >= 4) {
            cyui::property(message("Float").c_str());
            ImGui::Text("%.9g", inspect_float(page, value, order).value);
        }
    }
    cyui::endProperties();
}

} // namespace

void HexViewState::select(Range range) noexcept {
    range.length = std::max<Offset>(1, range.length);
    selection_ = range;
    page_ = page_start(range.offset);
}

void draw_hex_view(const char* id, HexViewState& state, const ByteSource& source) {
    const cyui::ScopedID scope(id);
    const auto size = source.size();
    if (size == 0) {
        state.clear_selection();
        cyui::emptyState(message("Empty source").c_str(), message("There are no bytes to display.").c_str());
        return;
    }
    if (state.selection_ && state.selection_->offset >= size) state.clear_selection();
    if (state.selection_) state.selection_->length = std::min(state.selection_->length, size - state.selection_->offset);
    state.page_ = std::min(state.page_, page_start(size - 1));
    const auto available_width = ImGui::GetContentRegionAvail().x;

    {
        const cyui::ScopedDisabled disabled(state.page_ == 0);
        if (cyui::button(label("Previous page").c_str())) state.select({state.page_ - page_bytes, 1});
    }
    ImGui::SameLine();
    {
        const cyui::ScopedDisabled disabled(size - state.page_ <= page_bytes);
        if (cyui::button(label("Next page").c_str())) state.select({state.page_ + page_bytes, 1});
    }
    if (available_width >= cyui::dp(560)) ImGui::SameLine(0, cyui::dp(16));
    ImGui::SetNextItemWidth(std::min(available_width, cyui::dp(176)));
    const auto go = ImGui::InputTextWithHint("##offset", message("Hexadecimal offset").c_str(),
        state.offset_input_.data(), state.offset_input_.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    if (available_width >= cyui::dp(300)) ImGui::SameLine();
    if (cyui::button(label("Go to offset").c_str()) || go) {
        const auto offset = parse_offset(state.offset_input_.data());
        state.invalid_offset_ = !offset || *offset >= size;
        if (!state.invalid_offset_) state.select({*offset, 1});
    }
    if (state.invalid_offset_) notice("Enter a hexadecimal offset within the source.");

    const Range visible{state.page_, std::min(page_bytes, size - state.page_)};
    const Range input{visible.offset, std::min(page_bytes + value_widths.back() - 1, size - visible.offset)};
    if (state.cached_source_ != &source || state.cached_range_ != input) {
        state.cached_source_ = &source;
        state.cached_range_ = input;
        state.read_error_.clear();
        try {
            state.cached_bytes_ = read_bytes(source, input, input.length);
        } catch (const std::exception& error) {
            state.cached_bytes_.clear();
            state.read_error_ = error.what();
        }
    }
    if (!state.read_error_.empty()) {
        cyui::callout(cyui::Tone::error, state.read_error_.c_str());
        if (cyui::button(label("Retry").c_str())) state.cached_source_ = nullptr;
        return;
    }
    cyui::textDim("%s–%s  /  %s", hex(visible.offset).c_str(),
        hex(visible.offset + visible.length - 1).c_str(), hex(size).c_str());
    const auto inspector = [&] {
        if (state.selection_ && visible.contains({state.selection_->offset, 1})) {
            draw_value(MemorySource(state.cached_bytes_), state.selection_->offset - visible.offset,
                state.width_index_, state.byte_order_);
        } else {
            dim("Select a byte to inspect its value.");
        }
    };
    if (available_width >= cyui::dp(780)
        && ImGui::BeginTable("hex layout", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("##bytes", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableSetupColumn("##values", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableNextColumn();
        draw_bytes(visible, state.cached_bytes_, state);
        ImGui::TableNextColumn();
        inspector();
        ImGui::EndTable();
    } else {
        draw_bytes(visible, state.cached_bytes_, state);
        inspector();
    }
}

} // namespace cybinarylab::ui
