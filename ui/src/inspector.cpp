#include "detail.hpp"

#include <chrono>
#include <cmath>
#include <cstring>

namespace cybinarylab::ui::detail {
namespace {

constexpr Offset inspect_bytes = 256;

std::string utc(std::int64_t seconds) {
    // Plausible evidence dates only: an arbitrary 64-bit value is rarely a timestamp.
    if (seconds < 0 || seconds > 4'102'444'800) return "—"; // 2100-01-01
    using namespace std::chrono;
    const sys_seconds time{std::chrono::seconds(seconds)};
    const auto day = floor<days>(time);
    const year_month_day date{day};
    const hh_mm_ss clock{time - day};
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u %02lld:%02lld:%02lld UTC", static_cast<int>(date.year()),
        static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
        static_cast<long long>(clock.hours().count()), static_cast<long long>(clock.minutes().count()),
        static_cast<long long>(clock.seconds().count()));
    return buffer;
}

std::string filetime(std::uint64_t value) {
    if (value == 0) return "—";
    constexpr std::uint64_t epoch_difference = 11'644'473'600ull;
    const auto seconds = value / 10'000'000ull;
    if (seconds < epoch_difference) return "—";
    return utc(static_cast<std::int64_t>(seconds - epoch_difference));
}

std::string dos_time(std::uint32_t value) {
    const auto time = value & 0xffffu;
    const auto date = value >> 16;
    const auto year = 1980 + (date >> 9);
    const auto month = (date >> 5) & 15;
    const auto day = date & 31;
    const auto hours = time >> 11;
    const auto minutes = (time >> 5) & 63;
    const auto seconds = (time & 31) * 2;
    if (month < 1 || month > 12 || day < 1 || hours > 23 || minutes > 59 || seconds > 59) return "—";
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u %02u:%02u:%02u", year, month, day, hours, minutes, seconds);
    return buffer;
}

std::uint64_t load(const Bytes& bytes, std::size_t width, bool big) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        const auto byte = static_cast<std::uint64_t>(bytes[big ? i : width - 1 - i]);
        value = (value << 8) | byte;
    }
    return value;
}

std::int64_t sign_extend(std::uint64_t value, std::size_t width) {
    if (width == 8) return static_cast<std::int64_t>(value);
    const auto bits = width * 8;
    const auto sign = 1ull << (bits - 1);
    return static_cast<std::int64_t>((value ^ sign) - sign);
}

std::string guid(const Bytes& b) {
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "{%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
        b[3], b[2], b[1], b[0], b[5], b[4], b[7], b[6], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return buffer;
}

void value_row(const char* type, const std::string& value) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    cyui::textDim("%s", message(type).c_str());
    ImGui::TableSetColumnIndex(1);
    const cyui::ScopedFont mono(cyui::monoFont());
    ImGui::PushID(type);
    if (ImGui::Selectable((value + "##value").c_str())) {
        ImGui::SetClipboardText(value.c_str());
        cyui::notify(message("Copied to the clipboard").c_str(), cyui::Tone::success, 2.0f);
    }
    ImGui::PopID();
}

} // namespace

Request inspector(WorkspaceState& state, const WorkspaceData& data) {
    auto& f = Access::fields(state);
    Request request;
    cyui::heading(message("Inspector").c_str(), 2);
    const auto selection = state.selection();
    const auto size = data.source->size();
    if (!selection || selection->offset >= size) {
        cyui::space(8.0f);
        ImGui::PushTextWrapPos(0.0f);
        dim("Click a byte in the hex view, or drag to select a range. Use Shift to extend the selection.");
        ImGui::PopTextWrapPos();
        cyui::space(8.0f);
        cyui::sectionTitle(message("Keyboard").c_str());
        const auto shortcut = [](const char* keys, const char* key) {
            cyui::kbd(keys);
            ImGui::SameLine();
            cyui::textDim("%s", message(key).c_str());
        };
        shortcut("Ctrl+O", "Open a file");
        shortcut("Ctrl+G", "Go to offset");
        shortcut("Ctrl+F", "Find bytes or text");
        shortcut("F5", "Run the full analysis");
        shortcut("Ctrl+1…0", "Switch page");
        shortcut("Ctrl+C", "Copy the selection as hex");
        return request;
    }

    // Read up to 256 bytes from the selection start once per change.
    const Range wanted{selection->offset, std::min(inspect_bytes, size - selection->offset)};
    if (f.inspected_source != data.source || f.inspected != wanted) {
        f.inspected_source = data.source;
        f.inspected = wanted;
        f.inspected_error.clear();
        try {
            f.inspected_bytes = read_bytes(*data.source, wanted, wanted.length);
        } catch (const std::exception& error) {
            f.inspected_bytes.clear();
            f.inspected_error = error.what();
        }
    }

    if (!ImGui::BeginChild("inspector scroll", ImVec2(0, 0))) {
        ImGui::EndChild();
        return request;
    }
    // Selection.
    if (cyui::beginSection(label("Selection").c_str(), true)) {
        if (cyui::beginProperties("selection", 96.0f)) {
            cyui::property(message("Start").c_str());
            text(hex(selection->offset) + "  (" + grouped(selection->offset) + ")");
            cyui::property(message("End").c_str());
            text(hex(selection->offset + selection->length - 1));
            cyui::property(message("Length").c_str());
            text(grouped(selection->length) + (selection->length >= 1024 ? "  (" + human_size(selection->length) + ")" : ""));
            if (data.executable) {
                for (const auto& image : data.executable->images) {
                    if (!image.bytes.contains({selection->offset, 1})) continue;
                    const auto addresses = file_offset_to_va(image, selection->offset);
                    if (!addresses.empty()) {
                        cyui::property(message("Virtual address").c_str());
                        text(hex(addresses.front()));
                    }
                    for (const auto& section : image.sections) {
                        if (section.file_bytes && section.file_bytes->contains({selection->offset, 1})) {
                            cyui::property(message("Section").c_str());
                            text(section.name.empty() ? message("Unnamed section") : section.name);
                            break;
                        }
                    }
                    break;
                }
            }
            for (const auto& bookmark : data.case_file.bookmarks) {
                if (!bookmark.bytes.contains({selection->offset, 1})) continue;
                cyui::property(message("Bookmark").c_str());
                text(bookmark.label);
                break;
            }
            std::vector<const HexAnnotation*> path;
            if (annotation_at(data.annotations, selection->offset, &path)) {
                cyui::property(message("Inside").c_str());
                std::string chain;
                for (const auto* node : path) chain += (chain.empty() ? "" : " › ") + node->label;
                ImGui::PushTextWrapPos(0.0f);
                text(chain);
                ImGui::PopTextWrapPos();
            } else if (data.signatures) {
                for (const auto& hit : data.signatures->hits) {
                    if (hit.bytes && hit.bytes->contains({selection->offset, 1})) {
                        cyui::property(message("Inside").c_str());
                        text(hit.format + "  " + hex(hit.bytes->offset));
                        break;
                    }
                }
            }
            cyui::endProperties();
        }
        bool scoped = f.scope_selection;
        if (cyui::toggleSwitch(label("Limit analyses to the selection").c_str(), &scoped)) f.scope_selection = scoped;
        if (cyui::iconTextButton(cyui::icon::copy, label("Copy hex").c_str())) {
            try {
                const auto bytes = read_bytes(*data.source, {selection->offset, std::min<Offset>(selection->length, 1 << 20)},
                    1 << 20);
                std::string out;
                char pair[4];
                for (const auto byte : bytes) {
                    std::snprintf(pair, sizeof(pair), out.empty() ? "%02X" : " %02X", static_cast<unsigned>(byte));
                    out += pair;
                }
                ImGui::SetClipboardText(out.c_str());
                cyui::notify(message("Copied to the clipboard").c_str(), cyui::Tone::success, 2.0f);
            } catch (const std::exception& error) {
                cyui::notify(error.what(), cyui::Tone::error);
            }
        }
        ImGui::SameLine();
        if (cyui::iconTextButton(cyui::icon::flag, label("Bookmark").c_str())) {
            request = BookmarkRequest{BookmarkRequest::Operation::add, 0,
                {*selection, message("Bookmark") + " " + std::to_string(data.case_file.bookmarks.size() + 1), {}}};
        }
        cyui::tooltip(message("Add a bookmark (Ctrl+B)").c_str());
        if (cyui::iconTextButton(cyui::icon::save, label("Export…").c_str())) {
            std::string stem(data.source_name.empty() ? std::string_view("evidence") : data.source_name);
            request = ExportRequest{{*selection}, stem + "_" + hex(selection->offset) + ".bin"};
        }
        cyui::endSection();
    }

    if (!f.inspected_error.empty()) {
        cyui::callout(cyui::Tone::error, f.inspected_error.c_str());
        ImGui::EndChild();
        return request;
    }
    const auto& bytes = f.inspected_bytes;

    // Values at the selection start.
    if (cyui::beginSection(label("Values").c_str(), true)) {
        const auto little = message("Little endian");
        const auto big = message("Big endian");
        const char* orders[]{little.c_str(), big.c_str()};
        cyui::segmented("byte order", orders, 2, &f.byte_order);
        const bool big_endian = f.byte_order == 1;
        if (ImGui::BeginTable("values", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("type", ImGuiTableColumnFlags_WidthFixed, cyui::dp(86.0f));
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
            const auto n = bytes.size();
            if (n >= 1) {
                char bits[9]{};
                for (int i = 0; i < 8; ++i) bits[i] = (bytes[0] >> (7 - i)) & 1 ? '1' : '0';
                value_row("Binary", bits);
                value_row("uint8", std::to_string(bytes[0]));
                value_row("int8", std::to_string(static_cast<std::int8_t>(bytes[0])));
            }
            for (const std::size_t width : {std::size_t{2}, std::size_t{4}, std::size_t{8}}) {
                if (n < width) break;
                const auto value = load(bytes, width, big_endian);
                const auto bits = std::to_string(width * 8);
                value_row(("uint" + bits).c_str(), std::to_string(value));
                value_row(("int" + bits).c_str(), std::to_string(sign_extend(value, width)));
            }
            char number[48];
            if (n >= 4) {
                const auto raw = static_cast<std::uint32_t>(load(bytes, 4, big_endian));
                float value;
                std::memcpy(&value, &raw, sizeof(value));
                std::snprintf(number, sizeof(number), "%.9g", value);
                value_row("float32", number);
            }
            if (n >= 8) {
                const auto raw = load(bytes, 8, big_endian);
                double value;
                std::memcpy(&value, &raw, sizeof(value));
                std::snprintf(number, sizeof(number), "%.17g", value);
                value_row("float64", number);
            }
            if (n >= 4) {
                const auto raw = static_cast<std::uint32_t>(load(bytes, 4, big_endian));
                value_row("Unix time", utc(raw));
                value_row("DOS date", dos_time(raw));
            }
            if (n >= 8) value_row("FILETIME", filetime(load(bytes, 8, big_endian)));
            if (n >= 16) value_row("GUID", guid(bytes));
            ImGui::EndTable();
        }
        faint("Click a value to copy it.");
        cyui::endSection();
    }

    // Text decoding of the selection.
    if (cyui::beginSection(label("Text").c_str(), true)) {
        const char* encodings[]{"ASCII", "UTF-8", "UTF-16 LE", "UTF-16 BE"};
        cyui::segmented("encoding", encodings, 4, &f.text_encoding);
        const auto length = std::min<Offset>(selection->length > 1 ? selection->length : inspect_bytes, bytes.size());
        try {
            const MemorySource memory(std::span<const std::uint8_t>(bytes.data(), static_cast<std::size_t>(length)));
            const auto encoding = static_cast<TextEncoding>(std::clamp(f.text_encoding, 0, 3));
            auto decoded = inspect_text(memory, memory.extent(), encoding, inspect_bytes);
            for (auto& c : decoded.utf8) {
                if (static_cast<unsigned char>(c) < 0x20 && c != '\n' && c != '\t') c = '.';
            }
            const cyui::ScopedFont mono(cyui::monoFont());
            ImGui::PushTextWrapPos(0.0f);
            text(decoded.utf8);
            ImGui::PopTextWrapPos();
            if (!decoded.invalid_sequences.empty()) {
                cyui::textFaint("%s %zu", message("Invalid sequences:").c_str(), decoded.invalid_sequences.size());
            }
        } catch (const std::exception& error) {
            cyui::textFaint("%s", error.what());
        }
        cyui::endSection();
    }
    ImGui::EndChild();
    return request;
}

} // namespace cybinarylab::ui::detail
