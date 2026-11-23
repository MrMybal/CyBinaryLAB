#include "detail.hpp"

#include <cmath>

namespace cybinarylab::ui::detail {
namespace {

std::string plural(std::size_t count, const char* one, const char* many) {
    return grouped(count) + " " + message(count == 1 ? one : many);
}

void image_picker(const ExecutableInfo& executable, std::size_t& index, std::size_t& section_index) {
    index = std::min(index, executable.images.size() - 1);
    if (executable.images.size() == 1) return;
    cyui::textDim("%s", message("Image").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(cyui::dp(240));
    if (ImGui::BeginCombo("##image", executable.images[index].architecture.c_str())) {
        for (std::size_t i = 0; i < executable.images.size(); ++i) {
            const cyui::ScopedID item(&executable.images[i]);
            const auto& image = executable.images[i];
            const auto title = image.architecture + "  " + hex(image.bytes.offset) + "###image";
            if (ImGui::Selectable(title.c_str(), index == i)) {
                index = i;
                section_index = 0;
            }
            if (index == i) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
}

std::optional<Range> file_range_of(const ExecutableImage& image, std::optional<Offset> address) {
    if (!address) return std::nullopt;
    const auto offsets = va_to_file_offset(image, *address);
    if (offsets.size() != 1) return std::nullopt;
    return Range{offsets.front(), 1};
}

void hex_bytes(const Bytes& bytes, const Bytes& other) {
    const auto& p = cyui::palette();
    const cyui::ScopedFont mono(cyui::monoFont());
    std::string line;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        char pair[3];
        std::snprintf(pair, sizeof(pair), "%02X", static_cast<unsigned>(bytes[i]));
        const bool differs = i >= other.size() || other[i] != bytes[i];
        if (i != 0) ImGui::SameLine(0, ImGui::CalcTextSize(" ").x);
        cyui::textColoured(differs ? p.error : p.textDim, "%s", pair);
    }
    if (bytes.empty()) cyui::textFaint("%s", message("(empty)").c_str());
}

} // namespace

// ---- Executable ------------------------------------------------------------------------------

Request executable_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Executable", "Headers, sections, imports and symbols of PE, ELF and Mach-O images, with file offsets and virtual addresses.");
    const bool available = lief_available();
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Inspect executable", data.busy || !available || range.length == 0)) {
        request = AnalyzeRequest{AnalysisKind::executable, range};
    }
    ImGui::SameLine();
    busy_line(data);
    if (!available) notice("LIEF is unavailable in this build.", cyui::Tone::info);
    if (!data.executable) {
        if (!data.executable_note.empty()) cyui::callout(cyui::Tone::info, message(std::string(data.executable_note).c_str()).c_str());
        if (empty_page(cyui::icon::tiles, "No executable metadata",
                "Inspect a PE, ELF or Mach-O file, or a selection that contains one, to list its sections, imports and symbols.",
                available ? "Inspect executable" : nullptr, !data.busy)) {
            request = AnalyzeRequest{AnalysisKind::executable, range};
        }
        return request;
    }
    const auto& executable = *data.executable;
    if (executable.images.empty()) {
        dim("No executable images found.");
        return request;
    }
    cyui::space(2.0f);
    image_picker(executable, f.image_index, f.section_index);
    const auto& image = executable.images[f.image_index];
    cyui::badge(format_name(executable.format), cyui::Tone::accent);
    ImGui::SameLine();
    cyui::badge(image.architecture.c_str(), cyui::Tone::info);
    ImGui::SameLine();
    cyui::badge((std::to_string(image.bits) + "-BIT").c_str(), cyui::Tone::neutral);
    if (executable.universal) {
        ImGui::SameLine();
        cyui::badge(message("UNIVERSAL").c_str(), cyui::Tone::neutral);
    }
    if (image.relocatable) {
        ImGui::SameLine();
        cyui::badge(message("RELOCATABLE").c_str(), cyui::Tone::warning);
    }
    ImGui::SameLine();
    cyui::textDim("%s %s  ·  %s %s", message("Image base").c_str(), address(image.image_base).c_str(),
        message("Entry point").c_str(), address(image.entry_point).c_str());
    if (const auto entry = file_range_of(image, image.entry_point)) {
        ImGui::SameLine();
        if (cyui::linkText(label("Show entry point").c_str())) reveal = entry;
    }

    const auto sections_label = message("Sections") + " (" + std::to_string(image.sections.size()) + ")";
    const auto imports_label = message("Imports") + " (" + std::to_string(image.imports.size()) + ")";
    const auto symbols_label = message("Symbols") + " (" + std::to_string(image.symbols.size()) + ")";
    const auto libraries_label = message("Libraries") + " (" + std::to_string(image.libraries.size()) + ")";
    const auto indicators_label = message("Indicators") + " (" + std::to_string(data.indicators.size()) + ")";
    const char* tabs[]{indicators_label.c_str(), sections_label.c_str(), imports_label.c_str(), symbols_label.c_str(),
        libraries_label.c_str()};
    cyui::segmented("executable tabs", tabs, 5, &f.executable_tab);
    if (f.executable_tab == 2 || f.executable_tab == 3) {
        ImGui::SameLine();
        cyui::searchField("symbol filter", f.symbol_filter.data(), static_cast<int>(f.symbol_filter.size()),
            message("Filter").c_str(), cyui::dp(220.0f));
    }
    switch (f.executable_tab) {
    case 0: {
        ImGui::PushTextWrapPos(0.0f);
        faint("Leads that deserve a closer look, not a verdict: legitimate software raises some of them too.");
        ImGui::PopTextWrapPos();
        if (data.indicators.empty()) {
            notice("No indicator raised.", cyui::Tone::success);
            break;
        }
        const Table table("indicators", {"Weight", "Indicator"});
        table.rows(data.indicators.size(), [&](std::size_t index) {
            const auto& indicator = data.indicators[index];
            const auto score = static_cast<float>(indicator.score.value_or(0));
            if (ImGui::TableSetColumnIndex(0)) {
                cyui::progressBar(score, ImVec2(cyui::dp(80.0f), 0), nullptr,
                    score >= 0.6f ? cyui::Tone::warning : cyui::Tone::info);
            }
            if (ImGui::TableSetColumnIndex(1)) {
                if (link_row((indicator.detail + "##indicator").c_str()) && indicator.bytes) reveal = indicator.bytes;
            }
        });
        break;
    }
    case 1: {
        bool disassemble = false;
        if (auto clicked = sections(image, f.section_index, disassemble)) reveal = clicked;
        if (disassemble) f.page = Page::disassembly;
        break;
    }
    case 2: imports(image, f.symbol_filter.data()); break;
    case 3:
        if (auto clicked = symbols(image, f.symbol_filter.data())) reveal = clicked;
        break;
    default:
        if (image.libraries.empty()) dim("No libraries.");
        else {
            const Table table("libraries", {"Library"});
            table.rows(image.libraries.size(), [&](std::size_t index) { column(0, image.libraries[index]); });
        }
        break;
    }
    return request;
}

// ---- Disassembly -----------------------------------------------------------------------------

Request disassembly_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Disassembly", "Instructions of a code section, with file offsets and virtual addresses. Select bytes inside the section to start decoding there.");
    const bool enabled = capstone_available();
    if (!enabled) notice("Capstone is unavailable in this build.", cyui::Tone::info);
    if (!data.executable || data.executable->images.empty()) {
        if (empty_page(cyui::icon::code, "No executable metadata",
                "Disassembly needs the sections of the executable. Inspect it first.",
                lief_available() ? "Inspect executable" : nullptr, !data.busy)) {
            request = AnalyzeRequest{AnalysisKind::executable, data.source->extent()};
        }
        return request;
    }
    const auto& executable = *data.executable;
    image_picker(executable, f.image_index, f.section_index);
    if (executable.images.size() > 1) ImGui::SameLine();
    const auto& image = executable.images[f.image_index];
    const auto& sections = image.sections;
    if (f.section_index >= sections.size() || !file_code(sections[f.section_index])) {
        const auto first = std::ranges::find_if(sections, file_code);
        if (first == sections.end()) {
            dim("No file-backed executable sections.");
            return request;
        }
        f.section_index = static_cast<std::size_t>(first - sections.begin());
    }
    cyui::textDim("%s", message("Section").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(cyui::dp(220));
    if (ImGui::BeginCombo("##section", sections[f.section_index].name.c_str())) {
        for (std::size_t i = 0; i < sections.size(); ++i) {
            if (!file_code(sections[i])) continue;
            const cyui::ScopedID item(&sections[i]);
            const auto title = sections[i].name + "  " + hex(sections[i].file_bytes->offset) + "###code section";
            if (ImGui::Selectable(title.c_str(), i == f.section_index)) f.section_index = i;
            if (i == f.section_index) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    const auto machine = image.architecture_code;
    const bool arm_pe = executable.format == ExecutableFormat::pe
        && (machine == 0x01c0 || machine == 0x01c2 || machine == 0x01c4);
    const bool arm_non_pe = (executable.format == ExecutableFormat::elf && machine == 40)
        || (executable.format == ExecutableFormat::macho && machine == 12);
    const bool arm = arm_pe || arm_non_pe;
    if (arm) {
        ImGui::SameLine();
        auto choice = arm_non_pe ? std::max(0, f.arm_mode - 1) : f.arm_mode;
        const auto automatic = message("Automatic");
        const char* modes[]{automatic.c_str(), "ARM", "Thumb"};
        cyui::segmented("arm mode", modes + (arm_non_pe ? 1 : 0), arm_non_pe ? 2 : 3, &choice, cyui::dp(200));
        f.arm_mode = choice + (arm_non_pe ? 1 : 0);
    }
    const auto mode = arm ? static_cast<ArmMode>(f.arm_mode) : ArmMode::automatic;
    auto code = *sections[f.section_index].file_bytes;
    if (const auto memory = sections[f.section_index].virtual_range; memory && !image.relocatable) {
        code.length = std::min(code.length, memory->length);
    }
    const auto selection = f.scope_selection ? state.selection() : std::nullopt;
    const bool valid_range = !selection || code.contains(*selection);
    ImGui::SameLine();
    {
        const cyui::ScopedDisabled disabled(!enabled || data.busy || !valid_range);
        if (cyui::primaryButton(label("Disassemble").c_str())) {
            request = DisassembleRequest{f.image_index, f.section_index, {selection, 1ull << 20, 4096, mode}};
        }
    }
    ImGui::SameLine();
    busy_line(data);
    {
        const auto start = selection ? selection->offset : code.offset;
        cyui::textFaint("%s %s  ·  %s", message("Starts at").c_str(), hex(start).c_str(),
            selection ? message("the selection (scope: selection)").c_str() : message("the start of the section").c_str());
    }
    if (!valid_range) notice("The selection lies outside this executable section.");

    const auto& page = data.disassembly;
    if (page.result && page.image_index == f.image_index && page.section_index == f.section_index && page.arm_mode == mode) {
        const auto& result = *page.result;
        const auto next = result.next_offset;
        if (next && result.reason != DisassemblyStop::undecodable && result.bytes.contains({*next, 1})) {
            const cyui::ScopedDisabled disabled(!enabled || data.busy);
            if (cyui::button(label("Decode next page").c_str())) {
                const auto remaining = result.bytes.length - (*next - result.bytes.offset);
                request = DisassembleRequest{f.image_index, f.section_index,
                    {Range{*next, remaining}, 1ull << 20, 4096, mode}};
            }
            ImGui::SameLine();
        }
        if (auto clicked = draw_disassembly_view("disassembly", result)) reveal = clicked;
    } else {
        empty_page(cyui::icon::code, "Nothing decoded yet", "Choose a code section, then press Disassemble.");
    }
    return request;
}

// ---- Compare ---------------------------------------------------------------------------------

Request compare_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Compare", "Byte-level differences between the evidence and a second file, realigned after insertions and deletions.");
    if (!data.comparison_available || !data.comparison) {
        if (empty_page(cyui::icon::viewAll, "No comparison file",
                "Choose a second file, for example another version of the same document, to list every changed range.",
                "Choose comparison file…")) {
            request = HostAction::open_comparison;
        }
        return request;
    }
    if (cyui::beginProperties("compared files", 110.0f)) {
        cyui::property(message("Evidence").c_str());
        text(std::string(data.source_name) + "  ·  " + human_size(data.source->size()));
        cyui::property(message("Comparison").c_str());
        text(std::string(data.comparison_name) + "  ·  " + human_size(data.comparison->size()));
        ImGui::SameLine();
        if (cyui::linkText(label("Change…").c_str())) request = HostAction::open_comparison;
        ImGui::SameLine();
        if (cyui::linkText(label("Close").c_str())) request = HostAction::close_comparison;
        cyui::endProperties();
    }
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Compare files", data.busy)) request = AnalyzeRequest{AnalysisKind::compare, range};
    ImGui::SameLine();
    busy_line(data);
    if (!data.diff) {
        empty_page(cyui::icon::viewAll, "Not compared yet", "Press Compare files to list the differences.");
        return request;
    }
    const auto& diff = *data.diff;
    Offset left_changed = 0, right_changed = 0;
    for (const auto& hunk : diff.hunks) {
        left_changed += hunk.left.length;
        right_changed += hunk.right.length;
    }
    if (diff.hunks.empty()) {
        notice("The compared ranges are identical.", cyui::Tone::success);
        return request;
    }
    cyui::textDim("%s  ·  %s %s  ·  %s %s", plural(diff.hunks.size(), "difference", "differences").c_str(),
        human_size(left_changed).c_str(), message("in the evidence").c_str(), human_size(right_changed).c_str(),
        message("in the comparison").c_str());
    if (!diff.complete) notice("The result reached a configured limit.");

    // Preview of the selected hunk, read once.
    if (f.hunk && *f.hunk < diff.hunks.size()) {
        if (f.preview_hunk != f.hunk || f.preview_source != data.source || f.preview_peer != data.comparison) {
            f.preview_hunk = f.hunk;
            f.preview_source = data.source;
            f.preview_peer = data.comparison;
            const auto& hunk = diff.hunks[*f.hunk];
            try {
                f.preview_left = read_bytes(*data.source, {hunk.left.offset, std::min<Offset>(hunk.left.length, 24)}, 24);
                f.preview_right = read_bytes(*data.comparison, {hunk.right.offset, std::min<Offset>(hunk.right.length, 24)}, 24);
            } catch (const std::exception&) {
                f.preview_left.clear();
                f.preview_right.clear();
            }
        }
        if (cyui::beginCard("hunk preview", nullptr)) {
            cyui::textFaint("%s", message("Evidence").c_str());
            ImGui::SameLine(cyui::dp(110.0f));
            hex_bytes(f.preview_left, f.preview_right);
            cyui::textFaint("%s", message("Comparison").c_str());
            ImGui::SameLine(cyui::dp(110.0f));
            hex_bytes(f.preview_right, f.preview_left);
        }
        cyui::endCard();
    }

    const Table table("hunks", {"#", "Change", "Evidence range", "Comparison range"});
    table.rows(diff.hunks.size(), [&](std::size_t index) {
        const auto& hunk = diff.hunks[index];
        if (ImGui::TableSetColumnIndex(0)
            && link_row((std::to_string(index + 1) + "##hunk").c_str(), f.hunk == index)) {
            f.hunk = index;
            reveal = hunk.left.length ? hunk.left : Range{hunk.left.offset, 1};
        }
        if (ImGui::TableSetColumnIndex(1)) {
            const auto* kind = hunk.kind == DiffKind::insertion ? "Insertion"
                : hunk.kind == DiffKind::deletion ? "Deletion" : "Replacement";
            cyui::badge(message(kind).c_str(), hunk.kind == DiffKind::replacement ? cyui::Tone::warning
                : hunk.kind == DiffKind::insertion ? cyui::Tone::success : cyui::Tone::error);
        }
        column(2, range_text(hunk.left));
        column(3, range_text(hunk.right));
    });
    return request;
}

// ---- Bit planes ------------------------------------------------------------------------------

Request bit_planes_page(WorkspaceState& state, const WorkspaceData& data) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Bit planes", "Statistics of one bit of the decoded samples of a PNG, BMP or WAV file, to look for hidden data in the least significant bits.");
    const auto range = scope_bar(state, data);
    cyui::space(4.0f);
    if (cyui::beginCard("bit form", message("Parameters").c_str())) {
        if (cyui::beginProperties("bit parameters", 150.0f)) {
            cyui::property(message("Channel index").c_str(), message("0 is the first channel: red for RGB images, left for stereo audio.").c_str());
            ImGui::SetNextItemWidth(cyui::dp(120));
            ImGui::InputScalar("##channel", ImGuiDataType_U32, &f.channel);
            cyui::property(message("Bit").c_str(), message("0 is the least significant bit, where embedding usually happens.").c_str());
            ImGui::SetNextItemWidth(cyui::dp(200));
            ImGui::SliderInt("##bit", &f.bit, 0, 15);
            cyui::endProperties();
        }
        if (action_button("Analyze bit plane", data.busy || range.length == 0)) {
            request = BitPlaneRequest{range, f.channel, static_cast<std::uint8_t>(f.bit)};
        }
        ImGui::SameLine();
        busy_line(data);
    }
    cyui::endCard();
    cyui::space(4.0f);
    // JPEG stores DCT coefficients rather than pixels: embedding tools change those instead.
    if (cyui::beginSection(label("JPEG coefficients").c_str(), data.jpeg != nullptr)) {
        if (!jpeg_available()) {
            notice("JPEG analysis is unavailable in this build.", cyui::Tone::info);
        } else {
            if (action_button("Analyze JPEG coefficients", data.busy || range.length == 0, false)) {
                request = JpegRequest{range};
            }
            if (data.jpeg && !data.jpeg->statistics.empty()) {
                const auto& jpeg = *data.jpeg;
                ImGui::SameLine();
                cyui::textDim("%u × %u%s", jpeg.width, jpeg.height, jpeg.progressive ? message("  ·  progressive").c_str() : "");
                std::vector<std::string> names;
                for (const auto id : jpeg.component_ids) names.push_back(message("Component") + " " + std::to_string(id));
                std::vector<const char*> pointers;
                for (const auto& name : names) pointers.push_back(name.c_str());
                f.jpeg_component = std::clamp(f.jpeg_component, 0, static_cast<int>(pointers.size()) - 1);
                cyui::segmented("jpeg component", pointers.data(), static_cast<int>(pointers.size()), &f.jpeg_component);
                const auto& stats = jpeg.statistics[static_cast<std::size_t>(f.jpeg_component)];
                Offset zeros = 0, even = 0, odd = 0;
                for (std::size_t k = 1; k < 64; ++k) {
                    zeros += stats[k].zeros;
                    even += stats[k].even_nonzero;
                    odd += stats[k].odd_nonzero;
                }
                cyui::textDim("%s  %s / %s / %s", message("AC coefficients: zero / even / odd").c_str(), grouped(zeros).c_str(),
                    grouped(even).c_str(), grouped(odd).c_str());
                ImGui::PushTextWrapPos(0.0f);
                faint("Embedding in coefficients usually changes the balance of the values 1 and -1 and the share of even and odd values; compare with an image from the same camera.");
                ImGui::PopTextWrapPos();
                const Table table("jpeg stats", {"Position", "Zero", "Even", "Odd", "Negative"}, -1.0f, 8);
                table.rows(64, [&](std::size_t k) {
                    column(0, k == 0 ? std::string("DC") : std::to_string(k));
                    column(1, grouped(stats[k].zeros));
                    column(2, grouped(stats[k].even_nonzero));
                    column(3, grouped(stats[k].odd_nonzero));
                    column(4, grouped(stats[k].negative));
                });
            }
        }
        cyui::endSection();
    }
    if (!data.steganalysis) {
        empty_page(cyui::icon::photo, "No statistics yet",
            "Choose a channel and a bit, then analyze. RS statistics are added for bit 0 of images.");
        return request;
    }
    const auto& report = *data.steganalysis;
    if (cyui::beginCard("bit results", message("Results").c_str())) {
        const auto total = report.bits.zeros + report.bits.ones;
        const auto ones = total ? static_cast<double>(report.bits.ones) / static_cast<double>(total) : 0.0;
        if (cyui::beginProperties("bit statistics", 210.0f)) {
            cyui::property(message("Channel").c_str());
            text(std::string(report.channel) + "  ·  " + message("bit") + " " + std::to_string(report.bit));
            cyui::property(message("Ones").c_str(), message("Random data, and data hidden after encryption, give close to 50 %.").c_str());
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%.2f %%", ones * 100.0);
            cyui::progressBar(static_cast<float>(ones), ImVec2(-1, 0), buffer,
                std::abs(ones - 0.5) < 0.01 ? cyui::Tone::warning : cyui::Tone::accent);
            cyui::property(message("Zeros / ones").c_str());
            text(grouped(report.bits.zeros) + " / " + grouped(report.bits.ones));
            cyui::property(message("Transitions").c_str());
            text(grouped(report.bits.transitions));
            cyui::property(message("Bit entropy").c_str());
            ImGui::Text("%.5f", report.bits.entropy);
            cyui::property(message("Pair chi-square / pairs").c_str(),
                message("A low chi-square over many pairs means the value pairs are equalized, a sign of LSB replacement.").c_str());
            ImGui::Text("%.5f / %zu", report.bits.pair_chi_square, report.bits.chi_square_pairs);
            if (report.rs) {
                const auto& rs = *report.rs;
                cyui::property(message("RS groups").c_str());
                text(grouped(rs.groups));
                cyui::property(message("Regular / singular").c_str());
                text(grouped(rs.regular) + " / " + grouped(rs.singular));
                cyui::property(message("Inverse regular / singular").c_str());
                text(grouped(rs.inverse_regular) + " / " + grouped(rs.inverse_singular));
            }
            cyui::endProperties();
        }
        if (report.rs) {
            ImGui::PushTextWrapPos(0.0f);
            faint("Clean images usually show close regular counts with and without inversion. A growing gap between them suggests LSB replacement.");
            ImGui::PopTextWrapPos();
        }
    }
    cyui::endCard();
    return request;
}

// ---- Carving ---------------------------------------------------------------------------------

Request carving_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Carving", "Rebuild a fragmented PNG, ZIP, BMP or WAV file from fixed-size blocks, for example from a disk image. The first block of the area must contain the file header.");
    const auto size = data.source->size();
    if (!f.carve_initialized) {
        f.carve_initialized = true;
        f.carve_offset = 0;
        f.carve_length = std::min<Offset>(32 * 1024, size);
    }
    constexpr Offset blocks[]{512, 1024, 2048, 4096, 8192};
    if (cyui::beginCard("carve form", message("Area").c_str())) {
        if (cyui::beginProperties("carve parameters", 150.0f)) {
            cyui::property(message("Start offset").c_str());
            ImGui::SetNextItemWidth(cyui::dp(180));
            ImGui::InputScalar("##start", ImGuiDataType_U64, &f.carve_offset, nullptr, nullptr, "%llX",
                ImGuiInputTextFlags_CharsHexadecimal);
            cyui::property(message("Length").c_str());
            ImGui::SetNextItemWidth(cyui::dp(180));
            ImGui::InputScalar("##length", ImGuiDataType_U64, &f.carve_length);
            ImGui::SameLine();
            cyui::textFaint("%s", human_size(f.carve_length).c_str());
            cyui::property(message("Block size").c_str(), message("The allocation unit of the medium: 512 for sectors, 4096 for most file systems.").c_str());
            const char* names[]{"512", "1024", "2048", "4096", "8192"};
            cyui::segmented("block", names, 5, &f.carve_block, cyui::dp(300));
            cyui::endProperties();
        }
        if (const auto selection = state.selection()) {
            if (cyui::button(label("Use the selection").c_str())) {
                f.carve_offset = selection->offset;
                f.carve_length = selection->length;
            }
            ImGui::SameLine();
        }
        f.carve_offset = std::min(f.carve_offset, size);
        f.carve_length = std::min(f.carve_length, size - f.carve_offset);
        const Range area{f.carve_offset, f.carve_length};
        const auto block = blocks[std::clamp(f.carve_block, 0, 4)];
        if (action_button("Recover file", data.busy || area.length < block)) request = CarveRequest{area, block};
        ImGui::SameLine();
        busy_line(data);
    }
    cyui::endCard();
    cyui::space(4.0f);
    if (!data.fragments) {
        empty_page(cyui::icon::crop, "Nothing recovered yet", "Rebuilt files are validated with their checksums before they are listed here.");
        return request;
    }
    const auto& report = *data.fragments;
    cyui::textDim("%s  ·  %s %s", plural(report.recoveries.size(), "recovered file", "recovered files").c_str(),
        grouped(report.attempts).c_str(), message("attempts").c_str());
    if (!report.complete) notice("The search stopped at a configured budget: other arrangements were not tried.");
    if (report.recoveries.empty()) {
        dim("No arrangement of the blocks produced a valid file.");
        return request;
    }
    if (!ImGui::BeginChild("recoveries", ImVec2(0, 0))) {
        ImGui::EndChild();
        return request;
    }
    for (std::size_t i = 0; i < report.recoveries.size(); ++i) {
        const auto& recovery = report.recoveries[i];
        const cyui::ScopedID item(static_cast<int>(i));
        if (cyui::beginCard("recovery", nullptr)) {
            cyui::badge(fragment_format(recovery.format), cyui::Tone::accent);
            ImGui::SameLine();
            cyui::badge(message(recovery.verification == FragmentVerification::checksums ? "Checksums validated"
                : "Validated structure").c_str(), cyui::Tone::success);
            ImGui::SameLine();
            cyui::textDim("%s  ·  %s", human_size(recovery.size).c_str(),
                plural(recovery.extents.size(), "fragment", "fragments").c_str());
            ImGui::SameLine();
            const auto export_label = label("Export…");
            cyui::alignRight(cyui::buttonWidth(export_label.c_str()));
            if (cyui::button(export_label.c_str())) {
                ExportRequest out;
                for (const auto& extent : recovery.extents) out.extents.push_back(extent.physical);
                std::string stem(data.source_name.empty() ? std::string_view("evidence") : data.source_name);
                std::string extension = fragment_format(recovery.format);
                for (auto& c : extension) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                out.suggested_name = stem + "_recovered_" + std::to_string(i + 1) + "." + extension;
                request = std::move(out);
            }
            {
                const cyui::ScopedFont mono(cyui::monoFont(), 0.9f);
                cyui::textFaint("SHA-256  %s", recovery.sha256.c_str());
            }
            for (const auto& extent : recovery.extents) {
                const cyui::ScopedID id(&extent);
                cyui::textDim("%s", range_text(extent.logical).c_str());
                ImGui::SameLine();
                cyui::textFaint("←");
                ImGui::SameLine();
                if (cyui::linkText((range_text(extent.physical) + "##physical").c_str())) reveal = extent.physical;
            }
        }
        cyui::endCard();
    }
    ImGui::EndChild();
    return request;
}

} // namespace cybinarylab::ui::detail
