#include "detail.hpp"

#include <cmath>
#include <numeric>

namespace cybinarylab::ui::detail {
namespace {

std::optional<Offset> parse_offset(std::string_view value) {
    while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
    while (!value.empty() && value.back() == ' ') value.remove_suffix(1);
    int base = 16;
    if (value.starts_with("#")) {
        base = 10;
        value.remove_prefix(1);
    } else if (value.starts_with("0x") || value.starts_with("0X")) {
        value.remove_prefix(2);
    }
    if (value.empty()) return std::nullopt;
    Offset offset{};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), offset, base);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) return std::nullopt;
    return offset;
}

// UTF-8 text to code points; invalid bytes become U+FFFD.
std::vector<char32_t> code_points(std::string_view text) {
    std::vector<char32_t> out;
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        const int extra = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        bool valid = extra >= 0 && i + static_cast<std::size_t>(extra) < text.size();
        char32_t value = extra <= 0 ? c : c & (0x3f >> extra);
        for (int k = 1; valid && k <= extra; ++k) {
            const auto next = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            valid = (next & 0xc0) == 0x80;
            value = (value << 6) | (next & 0x3f);
        }
        if (!valid) {
            out.push_back(0xfffd);
            ++i;
            continue;
        }
        out.push_back(value);
        i += static_cast<std::size_t>(extra) + 1;
    }
    return out;
}

HexPattern text_pattern(std::string_view text, bool utf16) {
    HexPattern pattern;
    if (!utf16) {
        for (const auto c : text) pattern.push_back({static_cast<std::uint8_t>(c), 0xff});
        return pattern;
    }
    const auto unit = [&](std::uint16_t value) {
        pattern.push_back({static_cast<std::uint8_t>(value & 0xff), 0xff});
        pattern.push_back({static_cast<std::uint8_t>(value >> 8), 0xff});
    };
    for (auto point : code_points(text)) {
        if (point >= 0x10000) {
            point -= 0x10000;
            unit(static_cast<std::uint16_t>(0xd800 + (point >> 10)));
            unit(static_cast<std::uint16_t>(0xdc00 + (point & 0x3ff)));
        } else {
            unit(static_cast<std::uint16_t>(point));
        }
    }
    return pattern;
}

const char* string_category(std::string_view value) {
    if (value.find("http://") != std::string_view::npos || value.find("https://") != std::string_view::npos
        || value.find("ftp://") != std::string_view::npos) return "URL";
    if (value.find("HKEY_") != std::string_view::npos || value.find("SOFTWARE\\") != std::string_view::npos) {
        return "Registry";
    }
    const auto at = value.find('@');
    if (at != std::string_view::npos && at > 0 && value.find('.', at) != std::string_view::npos
        && value.find(' ') == std::string_view::npos) return "E-mail";
    if ((value.size() > 2 && value[1] == ':' && (value[2] == '\\' || value[2] == '/')) || value.starts_with("\\\\")
        || value.starts_with("/usr/") || value.starts_with("/etc/") || value.starts_with("/tmp/")
        || value.starts_with("/home/")) return "Path";
    const auto dot = value.find_last_of('.');
    if (dot != std::string_view::npos && dot + 4 == value.size()) {
        const auto ext = value.substr(dot + 1);
        if (ext == "dll" || ext == "exe" || ext == "sys" || ext == "DLL" || ext == "EXE") return "Module";
    }
    return nullptr;
}

std::string extension_of(std::string_view name) {
    const auto dot = name.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 == name.size()) return {};
    std::string out(name.substr(dot + 1));
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

struct EntropySummary {
    double average{};
    double minimum{8};
    double maximum{};
    double high_share{};
};

constexpr double high_entropy = 7.5;

EntropySummary summarize(const std::vector<EntropyPoint>& points) {
    EntropySummary out;
    if (points.empty()) return {};
    double weighted = 0;
    double total = 0;
    double high = 0;
    for (const auto& point : points) {
        const auto length = static_cast<double>(point.bytes.length);
        weighted += point.bits_per_byte * length;
        total += length;
        if (point.bits_per_byte >= high_entropy) high += length;
        out.minimum = std::min(out.minimum, point.bits_per_byte);
        out.maximum = std::max(out.maximum, point.bits_per_byte);
    }
    out.average = total > 0 ? weighted / total : 0;
    out.high_share = total > 0 ? high / total : 0;
    return out;
}

struct Region {
    Range bytes;
    double mean{};
};

std::vector<Region> high_regions(const std::vector<EntropyPoint>& points) {
    std::vector<Region> out;
    double sum = 0;
    std::size_t count = 0;
    for (const auto& point : points) {
        if (point.bits_per_byte < high_entropy) {
            if (count) out.back().mean = sum / static_cast<double>(count);
            count = 0;
            sum = 0;
            continue;
        }
        if (count == 0) out.push_back({point.bytes, 0});
        else {
            auto& last = out.back().bytes;
            const auto end = std::max(last.offset + last.length, point.bytes.offset + point.bytes.length);
            last.length = end - last.offset;
        }
        sum += point.bits_per_byte;
        ++count;
    }
    if (count) out.back().mean = sum / static_cast<double>(count);
    return out;
}

void status_row(bool done, const std::string& name, const std::string& summary) {
    const auto& p = cyui::palette();
    cyui::statusDot(done ? p.success : p.textFaint);
    ImGui::SameLine();
    text(name);
    ImGui::SameLine();
    cyui::textDim("%s", summary.c_str());
}

std::string count_text(std::size_t count, const char* one, const char* many, bool complete = true) {
    return grouped(count) + (complete ? "" : "+") + " " + message(count == 1 ? one : many);
}

void finding(cyui::Tone tone, const std::string& line) {
    const auto& p = cyui::palette();
    cyui::statusDot(tone == cyui::Tone::neutral ? p.textDim : cyui::toneColour(tone));
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    text(line);
    ImGui::PopTextWrapPos();
}

bool card_link(const char* key) {
    ImGui::SameLine();
    const auto text_label = label(key);
    cyui::alignRight(cyui::buttonWidth(text_label.c_str()));
    return cyui::ghostButton(text_label.c_str());
}

} // namespace

// ---- Overview --------------------------------------------------------------------------------

Request overview_page(WorkspaceState& state, const WorkspaceData& data) {
    auto& f = Access::fields(state);
    Request request;
    const auto size = data.source->size();
    const auto name = data.source_name.empty() ? message("Evidence") : std::string(data.source_name);
    cyui::heading(name.c_str(), 1);
    {
        std::string subtitle = human_size(size) + "  ·  " + grouped(size) + " " + message("bytes");
        if (!data.identity.empty()) subtitle += "  ·  " + data.identity.front().format;
        cyui::textDim("%s", subtitle.c_str());
    }
    cyui::space(6.0f);
    const auto range = scope_bar(state, data);
    {
        const cyui::ScopedDisabled disabled(data.busy || size == 0);
        if (cyui::iconTextButton(cyui::icon::play, label("Run full analysis").c_str(), cyui::Variant::primary)) {
            request = AnalyzeRequest{AnalysisKind::full, range};
        }
    }
    cyui::tooltip(message("Hash, signature scan, strings, entropy and executable inspection, one after the other (F5).").c_str());
    ImGui::SameLine();
    busy_line(data);
    cyui::space(6.0f);

    const auto width = ImGui::GetContentRegionAvail().x;
    const int columns = width >= cyui::dp(820.0f) ? 2 : 1;
    if (!ImGui::BeginChild("overview scroll", ImVec2(0, 0))) {
        ImGui::EndChild();
        return request;
    }
    if (ImGui::BeginTable("overview", columns, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();

        // Identification.
        if (cyui::beginCard("identity", message("Identification").c_str())) {
            const auto extension = extension_of(data.source_name);
            if (data.identity.empty()) {
                dim("No known format signature at the start of the file.");
            } else {
                for (const auto& detection : data.identity) {
                    const cyui::ScopedID id(&detection);
                    cyui::badge(detection.format.c_str(), verification_tone(detection.verification));
                    ImGui::SameLine();
                    cyui::textDim("%s", message(verification_key(detection.verification)).c_str());
                    if (!detection.detail.empty()) {
                        ImGui::PushTextWrapPos(0.0f);
                        cyui::textFaint("%s", detection.detail.c_str());
                        ImGui::PopTextWrapPos();
                    }
                }
                if (!extension.empty()) {
                    const bool matches = std::ranges::any_of(data.identity,
                        [&](const Detection& detection) { return extension_matches(detection, extension); });
                    const bool known = std::ranges::any_of(data.identity,
                        [](const Detection& detection) { return !detection.extensions.empty(); });
                    if (matches) {
                        finding(cyui::Tone::success, message("The file extension matches its content."));
                    } else if (known) {
                        cyui::callout(cyui::Tone::warning, (message("Extension mismatch:") + " ." + extension + " → "
                            + data.identity.front().format).c_str());
                    }
                }
            }
            if (!data.pronom.empty()) {
                cyui::space(4.0f);
                cyui::sectionTitle("PRONOM");
                for (const auto& format : data.pronom) {
                    const cyui::ScopedID id(format.puid.c_str());
                    cyui::badge(format.puid.c_str(), cyui::Tone::info);
                    ImGui::SameLine();
                    text(format.name + (format.version.empty() ? std::string() : " " + format.version));
                    if (!format.mime_type.empty()) {
                        ImGui::SameLine();
                        cyui::textFaint("%s", format.mime_type.c_str());
                    }
                }
                faint("Candidate PRONOM formats for the identified type, from the bundled catalogue.");
            }
        }
        cyui::endCard();
        cyui::space(4.0f);

        // Evidence.
        if (cyui::beginCard("evidence", message("Evidence").c_str())) {
            if (cyui::beginProperties("evidence properties", 110.0f)) {
                cyui::property(message("Size").c_str());
                text(human_size(size) + "  (" + grouped(size) + ")");
                const auto digest_row = [&](const char* name, std::string_view value) {
                    cyui::property(name);
                    if (value.empty()) {
                        const cyui::ScopedDisabled disabled(data.busy);
                        const cyui::ScopedID id(name);
                        if (cyui::linkText(label("Compute").c_str())) {
                            request = AnalyzeRequest{AnalysisKind::hash, data.source->extent()};
                        }
                        return;
                    }
                    const std::string digest(value);
                    const cyui::ScopedID id(name);
                    {
                        const cyui::ScopedFont mono(cyui::monoFont(), 0.9f);
                        ImGui::PushTextWrapPos(0.0f);
                        if (ImGui::Selectable((digest + "##digest").c_str())) {
                            ImGui::SetClipboardText(digest.c_str());
                            cyui::notify(message("Copied to the clipboard").c_str(), cyui::Tone::success, 2.0f);
                        }
                        ImGui::PopTextWrapPos();
                    }
                    cyui::tooltip(message("Click to copy").c_str());
                };
                digest_row("SHA-256", data.sha256);
                digest_row("SHA-1", data.sha1);
                digest_row("MD5", data.md5);
                cyui::property(message("Comparison").c_str());
                if (data.comparison_available) {
                    text(data.comparison_name);
                    if (cyui::linkText(label("Open comparison").c_str())) f.page = Page::compare;
                } else if (cyui::linkText(label("Choose a file…").c_str())) {
                    request = HostAction::open_comparison;
                }
                cyui::endProperties();
            }
        }
        cyui::endCard();
        cyui::space(4.0f);

        if (columns == 2) ImGui::TableNextColumn();

        // Analyses.
        if (cyui::beginCard("analyses", message("Analyses").c_str())) {
            const auto row = [&](Page page, bool done, const std::string& summary, AnalysisKind kind, bool available = true) {
                const cyui::ScopedID id(static_cast<int>(page));
                status_row(done, page_title(page), summary);
                if (done) {
                    if (card_link("Open")) f.page = page;
                } else if (available) {
                    ImGui::SameLine();
                    const auto run = label("Run");
                    cyui::alignRight(cyui::buttonWidth(run.c_str()));
                    const cyui::ScopedDisabled disabled(data.busy);
                    if (cyui::button(run.c_str())) request = AnalyzeRequest{kind, range};
                }
            };
            row(Page::artifacts, data.signatures != nullptr,
                data.signatures ? count_text(data.signatures->hits.size(), "signature", "signatures", data.signatures->complete)
                                : message("Not run"), AnalysisKind::signatures);
            row(Page::strings, data.strings != nullptr,
                data.strings ? count_text(data.strings->hits.size(), "string", "strings", data.strings->complete)
                             : message("Not run"), AnalysisKind::triage);
            std::string entropy_summary = message("Not run");
            if (data.entropy && !data.entropy->empty()) {
                const auto s = summarize(*data.entropy);
                char buffer[64];
                std::snprintf(buffer, sizeof(buffer), "%.2f / %.2f", s.average, s.maximum);
                entropy_summary = message("average / maximum") + " " + buffer;
            }
            row(Page::entropy, data.entropy != nullptr, entropy_summary, AnalysisKind::triage);
            std::string executable_summary = !lief_available() ? message("Unavailable in this build")
                : !data.executable_note.empty() ? message(std::string(data.executable_note).c_str()) : message("Not run");
            if (data.executable && !data.executable->images.empty()) {
                const auto& image = data.executable->images.front();
                executable_summary = std::string(format_name(data.executable->format)) + " · " + image.architecture + " · "
                    + count_text(image.sections.size(), "section", "sections");
            }
            row(Page::executable, data.executable != nullptr, executable_summary, AnalysisKind::executable,
                lief_available() && data.executable_note.empty());
            if (data.comparison_available) {
                row(Page::compare, data.diff != nullptr,
                    data.diff ? count_text(data.diff->hunks.size(), "difference", "differences", data.diff->complete)
                              : message("Not run"), AnalysisKind::compare);
            }
        }
        cyui::endCard();
        cyui::space(4.0f);

        // Findings.
        if (cyui::beginCard("findings", message("Key findings").c_str())) {
            bool any = false;
            if (data.signatures) {
                std::vector<std::string> formats;
                std::size_t validated = 0;
                for (const auto& hit : data.signatures->hits) {
                    if (hit.verification != Verification::structure) continue;
                    ++validated;
                    if (std::ranges::find(formats, hit.format) == formats.end() && formats.size() < 6) formats.push_back(hit.format);
                }
                if (validated) {
                    std::string list;
                    for (const auto& format : formats) list += (list.empty() ? "" : ", ") + format;
                    finding(cyui::Tone::info, count_text(validated, "validated artifact", "validated artifacts") + " : " + list);
                    any = true;
                }
                const auto unverified = data.signatures->hits.size() - validated;
                if (unverified) {
                    finding(cyui::Tone::neutral, count_text(unverified, "unconfirmed signature", "unconfirmed signatures"));
                    any = true;
                }
            }
            if (data.entropy && !data.entropy->empty()) {
                const auto s = summarize(*data.entropy);
                if (s.high_share > 0.0) {
                    char buffer[96];
                    std::snprintf(buffer, sizeof(buffer), "%.0f %%", s.high_share * 100.0);
                    finding(s.high_share > 0.5 ? cyui::Tone::warning : cyui::Tone::info,
                        std::string(buffer) + " " + message("of the data has a very high entropy: compressed or encrypted content."));
                    any = true;
                }
            }
            if (data.strings) {
                std::size_t urls = 0, paths = 0;
                for (const auto& hit : data.strings->hits) {
                    const auto* category = string_category(hit.preview);
                    if (!category) continue;
                    if (std::string_view(category) == "URL") ++urls;
                    else if (std::string_view(category) == "Path") ++paths;
                }
                if (urls) {
                    finding(cyui::Tone::info, count_text(urls, "URL in the strings", "URLs in the strings"));
                    any = true;
                }
                if (paths) {
                    finding(cyui::Tone::info, count_text(paths, "file path in the strings", "file paths in the strings"));
                    any = true;
                }
            }
            if (data.executable && !data.executable->images.empty()) {
                const auto& image = data.executable->images.front();
                finding(cyui::Tone::info, std::string(format_name(data.executable->format)) + " " + image.architecture + " · "
                    + count_text(image.imports.size(), "import", "imports") + " · "
                    + count_text(image.libraries.size(), "library", "libraries"));
                any = true;
            }
            for (const auto& indicator : data.indicators) {
                if (indicator.score.value_or(0) < 0.6) continue;
                finding(cyui::Tone::warning, indicator.detail);
                any = true;
            }
            if (data.rule_matches && !data.rule_matches->matches.empty()) {
                std::string list;
                for (const auto& match : data.rule_matches->matches) {
                    if (list.size() < 80) list += (list.empty() ? "" : ", ") + match.rule;
                }
                finding(cyui::Tone::warning, count_text(data.rule_matches->matches.size(), "matching rule", "matching rules")
                    + " : " + list);
                any = true;
            }
            if (data.partitions) {
                finding(cyui::Tone::info, count_text(data.partitions->partitions.size(), "partition", "partitions") + " ("
                    + (data.partitions->scheme == PartitionScheme::gpt ? "GPT" : "MBR") + ")");
                any = true;
            }
            if (data.volume) {
                std::size_t deleted = 0;
                for (const auto& entry : data.volume->entries) deleted += entry.deleted;
                finding(deleted ? cyui::Tone::warning : cyui::Tone::info, data.volume->kind + " · "
                    + count_text(data.volume->entries.size(), "entry", "entries") + " · "
                    + count_text(deleted, "deleted entry", "deleted entries"));
                any = true;
            }
            if (!data.case_file.bookmarks.empty()) {
                finding(cyui::Tone::neutral, count_text(data.case_file.bookmarks.size(), "bookmark", "bookmarks"));
                any = true;
            }
            if (data.diff) {
                finding(data.diff->hunks.empty() ? cyui::Tone::success : cyui::Tone::warning,
                    data.diff->hunks.empty() ? message("The compared ranges are identical.")
                                             : count_text(data.diff->hunks.size(), "difference", "differences"));
                any = true;
            }
            if (!any) dim("Run the full analysis to collect findings.");
        }
        cyui::endCard();
        ImGui::EndTable();
    }
    if (data.entropy && !data.entropy->empty()) {
        cyui::space(4.0f);
        if (cyui::beginCard("profile", message("Entropy profile").c_str())) {
            if (const auto clicked = entropy_chart("overview entropy", *data.entropy, cyui::dp(120.0f), state.selection(), size)) {
                state.reveal(*clicked);
            }
            faint("Click the profile to show those bytes.");
        }
        cyui::endCard();
    }
    ImGui::EndChild();
    return request;
}

// ---- Hex -------------------------------------------------------------------------------------

Request hex_page(WorkspaceState& state, const WorkspaceData& data) {
    auto& f = Access::fields(state);
    Request request;
    const auto size = data.source->size();
    const auto selection = state.selection();
    const auto scope = f.scope_selection && selection && data.source->extent().contains(*selection)
        ? *selection : data.source->extent();

    // Keep the workspace's hex-or-decimal shortcut alongside the widget's inline hex field.
    if (f.focus_offset) {
        ImGui::OpenPopup("go to offset");
        f.focus_offset = false;
        f.invalid_offset = false;
    }
    if (ImGui::BeginPopup("go to offset")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(cyui::dp(230.0f));
        const bool go = ImGui::InputTextWithHint("##offset", message("Offset (hex or #decimal)").c_str(),
            f.offset_input.data(), f.offset_input.size(), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (cyui::button(label("Go to offset").c_str()) || go) {
            const auto offset = parse_offset(f.offset_input.data());
            f.invalid_offset = !offset || *offset >= size;
            if (!f.invalid_offset) {
                f.hex.select({*offset, 1});
                ImGui::CloseCurrentPopup();
            }
        }
        if (f.invalid_offset) notice("Enter an offset inside the file: hexadecimal, or decimal after #.");
        ImGui::EndPopup();
    }

    // Search.
    const char* modes[]{"Hex", "Text", "UTF-16"};
    cyui::segmented("pattern mode", modes, 3, &f.pattern_mode, cyui::dp(170.0f));
    ImGui::SameLine();
    if (f.focus_search) {
        ImGui::SetKeyboardFocusHere();
        f.focus_search = false;
    }
    const auto hint = f.pattern_mode == 0 ? message("Bytes, e.g. 50 4B ?? 04") : message("Text to find");
    ImGui::SetNextItemWidth(std::max(cyui::dp(140.0f), std::min(cyui::dp(300.0f), ImGui::GetContentRegionAvail().x * 0.35f)));
    const bool submit = ImGui::InputTextWithHint("##pattern", hint.c_str(), f.pattern.data(), f.pattern.size(),
        ImGuiInputTextFlags_EnterReturnsTrue);
    cyui::tooltip(message("Find bytes (Ctrl+F). ?? and nibble wildcards such as 4? are accepted in hex mode.").c_str());
    ImGui::SameLine();
    {
        const cyui::ScopedDisabled disabled(data.busy || f.pattern.front() == '\0');
        if (cyui::primaryButton(label("Find").c_str()) || (submit && !data.busy && f.pattern.front() != '\0')) {
            f.pattern_error.clear();
            try {
                auto pattern = f.pattern_mode == 0 ? parse_hex_pattern(f.pattern.data())
                                                   : text_pattern(f.pattern.data(), f.pattern_mode == 2);
                if (pattern.empty()) throw Error(ErrorCode::invalid_argument, message("Enter at least one byte."));
                request = HexSearchRequest{scope, std::move(pattern)};
            } catch (const std::exception& error) {
                f.pattern_error = error.what();
            }
        }
    }
    if (f.scope_selection && scope != data.source->extent()) {
        ImGui::SameLine();
        cyui::badge(message("IN SELECTION").c_str(), cyui::Tone::accent);
    }

    // Hit navigation.
    if (data.search) {
        const auto& hits = data.search->hits;
        if (f.hits_seen != data.search) {
            f.hits_seen = data.search;
            f.hit_index = 0;
            if (!hits.empty()) f.hex.select(hits.front());
        }
        ImGui::SameLine();
        cyui::toolbarSeparator();
        ImGui::SameLine();
        if (hits.empty()) {
            cyui::textDim("%s", message("No matches.").c_str());
        } else {
            f.hit_index = std::min(f.hit_index, hits.size() - 1);
            if (cyui::iconButton(cyui::icon::chevronUp, message("Previous match (Shift+F3)").c_str())
                || ImGui::Shortcut(ImGuiMod_Shift | ImGuiKey_F3, ImGuiInputFlags_RouteGlobal)) {
                f.hit_index = f.hit_index == 0 ? hits.size() - 1 : f.hit_index - 1;
                f.hex.select(hits[f.hit_index]);
            }
            ImGui::SameLine();
            if (cyui::iconButton(cyui::icon::chevronDown, message("Next match (F3)").c_str())
                || ImGui::Shortcut(ImGuiKey_F3, ImGuiInputFlags_RouteGlobal)) {
                f.hit_index = (f.hit_index + 1) % hits.size();
                f.hex.select(hits[f.hit_index]);
            }
            ImGui::SameLine();
            cyui::textDim("%zu / %zu%s", f.hit_index + 1, hits.size(), data.search->complete ? "" : "+");
        }
    }
    if (data.busy) {
        ImGui::SameLine();
        cyui::spinner("busy", 6.0f);
        cyui::tooltip(data.activity.empty() ? message("Analysis in progress").c_str() : std::string(data.activity).c_str());
    }
    if (!f.pattern_error.empty()) cyui::callout(cyui::Tone::warning, f.pattern_error.c_str());
    if (data.search && !data.search->complete) notice("The result reached a configured limit.");
    cyui::space(2.0f);

    const auto marks = highlights(data);
    const auto command = draw_hex_view("hex", f.hex, *data.source, marks);
    if (auto extra = handle(command, state, data); !std::holds_alternative<std::monostate>(extra)) request = std::move(extra);
    return request;
}

// ---- Artifacts -------------------------------------------------------------------------------

Request artifacts_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Artifacts", "File signatures found anywhere in the evidence, embedded files whose structure was validated, and their internal layout.");
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Scan for embedded files", data.busy || range.length == 0)) {
        request = AnalyzeRequest{AnalysisKind::signatures, range};
    }
    ImGui::SameLine();
    busy_line(data);
    if (!data.signatures) {
        if (empty_page(cyui::icon::library, "Not scanned yet",
                "The scan looks for PNG, JPEG, ZIP, PDF, executables and other formats everywhere in the evidence, "
                "then validates the structure of PNG, BMP, WAV and ZIP files.",
                "Scan for embedded files", !data.busy)) {
            request = AnalyzeRequest{AnalysisKind::signatures, range};
        }
        return request;
    }
    const auto& report = *data.signatures;
    const auto validated = std::ranges::count_if(report.hits,
        [](const Detection& hit) { return hit.verification == Verification::structure; });
    cyui::space(2.0f);
    cyui::textDim("%s  ·  %s", count_text(report.hits.size(), "signature", "signatures", report.complete).c_str(),
        count_text(static_cast<std::size_t>(validated), "validated artifact", "validated artifacts").c_str());
    ImGui::SameLine();
    cyui::alignRight(cyui::dp(240.0f));
    cyui::searchField("artifact filter", f.artifact_filter.data(), static_cast<int>(f.artifact_filter.size()),
        message("Filter by format or detail").c_str(), cyui::dp(240.0f));
    if (!report.complete) notice("The result reached a configured limit.");

    if (ImGui::BeginTabBar("artifact tabs")) {
        if (ImGui::BeginTabItem(label("Detections").c_str())) {
            cyui::TextFilter query;
            query.query = f.artifact_filter.data();
            std::vector<std::size_t> rows;
            for (std::size_t i = 0; i < report.hits.size(); ++i) {
                if (!query.active() || query.matches(report.hits[i].format, report.hits[i].detail)) rows.push_back(i);
            }
            if (rows.empty()) dim(report.hits.empty() ? "No file signatures found." : "No row matches the filter.");
            else {
                const Table table("signatures", {"Format", "Offset", "Size", "Status", "Detail", ""});
                table.rows(rows.size(), [&](std::size_t row) {
                    const auto& hit = report.hits[rows[row]];
                    const auto bytes = hit.bytes.value_or(hit.signature);
                    if (ImGui::TableSetColumnIndex(0) && link_row((hit.format + "###format").c_str())) reveal = bytes;
                    column(1, hex(bytes.offset));
                    column(2, hit.bytes ? human_size(hit.bytes->length) : "—");
                    if (ImGui::TableSetColumnIndex(3)) {
                        cyui::badge(message(verification_key(hit.verification)).c_str(), verification_tone(hit.verification));
                    }
                    if (ImGui::TableSetColumnIndex(4)) cyui::textDim("%s", hit.detail.c_str());
                    if (ImGui::TableSetColumnIndex(5)) {
                        if (hit.bytes && ImGui::SmallButton(label("Export…").c_str())) {
                            std::string extension = hit.extensions.empty() ? "bin" : hit.extensions.front();
                            std::string stem(data.source_name.empty() ? std::string_view("evidence") : data.source_name);
                            request = ExportRequest{{*hit.bytes}, stem + "_" + hex(hit.bytes->offset) + "." + extension};
                        }
                        const cyui::ScopedDisabled busy(data.busy);
                        if (hit.format == "zip" && hit.bytes) {
                            ImGui::SameLine();
                            if (ImGui::SmallButton(label("Contents").c_str())) {
                                request = ArchiveRequest{*hit.bytes};
                                f.artifact_tab = 2;
                                f.artifact_tab_request = true;
                            }
                        }
                        if (hit.format == "pdf" && pdf_available()) {
                            ImGui::SameLine();
                            if (ImGui::SmallButton(label("Attachments").c_str())) {
                                const auto size = data.source->size();
                                request = PdfRequest{{hit.offset, size - hit.offset}};
                                f.artifact_tab = 3;
                                f.artifact_tab_request = true;
                            }
                        }
                    }
                });
            }
            ImGui::EndTabItem();
        }
        const auto structure = label("Structure") + " (" + std::to_string(data.annotations.size()) + ")###structure";
        if (ImGui::BeginTabItem(structure.c_str())) {
            if (ImGui::BeginChild("tree", ImVec2(0, 0))) {
                const auto selection = state.selection();
                if (auto clicked = annotation_tree(data.annotations, selection ? std::optional(selection->offset) : std::nullopt)) {
                    reveal = clicked;
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        const auto select = [&](int tab) {
            if (!f.artifact_tab_request || f.artifact_tab != tab) return ImGuiTabItemFlags_None;
            f.artifact_tab_request = false;
            return ImGuiTabItemFlags_SetSelected;
        };
        if (data.archive) {
            const auto& zip = *data.archive;
            const auto contents = label("Contents") + " (" + std::to_string(zip.entries.size()) + ")###contents";
            if (ImGui::BeginTabItem(contents.c_str(), nullptr, select(2))) {
                cyui::textDim("ZIP%s  ·  %s  ·  %s", zip.zip64 ? "64" : "", hex(zip.bytes.offset).c_str(),
                    human_size(zip.bytes.length).c_str());
                if (zip.entries.empty()) dim("The archive is empty.");
                const Table table("zip entries", {"Name", "Size", "Packed", "Method", "CRC-32", ""});
                table.rows(zip.entries.size(), [&](std::size_t index) {
                    const auto& entry = zip.entries[index];
                    if (ImGui::TableSetColumnIndex(0) && link_row((entry.name + "##member").c_str())) reveal = entry.local_record;
                    column(1, human_size(entry.uncompressed_size));
                    column(2, human_size(entry.compressed.length));
                    column(3, entry.method == 0 ? message("Stored") : entry.method == 8 ? message("Deflate")
                        : std::to_string(entry.method));
                    char crc[12];
                    std::snprintf(crc, sizeof(crc), "%08X", entry.crc32);
                    if (ImGui::TableSetColumnIndex(4)) cyui::textDim("%s", crc);
                    const bool folder = !entry.name.empty() && entry.name.back() == '/';
                    if (ImGui::TableSetColumnIndex(5) && !folder && ImGui::SmallButton(label("Extract…").c_str())) {
                        ExportRequest out;
                        const auto slash = entry.name.find_last_of("/\\");
                        out.suggested_name = slash == std::string::npos ? entry.name : entry.name.substr(slash + 1);
                        if (out.suggested_name.empty()) out.suggested_name = "member.bin";
                        out.zip_entry = entry;
                        request = std::move(out);
                    }
                });
                ImGui::EndTabItem();
            }
        }
        if (data.pdf) {
            const auto& pdf = *data.pdf;
            const auto attachments = label("Attachments") + " (" + std::to_string(pdf.attachments.size()) + ")###attachments";
            if (ImGui::BeginTabItem(attachments.c_str(), nullptr, select(3))) {
                cyui::textDim("PDF %s%s", pdf.version.c_str(), pdf.encrypted ? message("  ·  encrypted").c_str() : "");
                if (pdf.attachments.empty()) dim("The document has no embedded files.");
                const Table table("pdf attachments", {"File name", "Type", "Declared size", "Object", ""});
                table.rows(pdf.attachments.size(), [&](std::size_t index) {
                    const auto& attachment = pdf.attachments[index];
                    column(0, attachment.filename.empty() ? attachment.key : attachment.filename);
                    column(1, attachment.mime_type);
                    column(2, attachment.declared_size ? human_size(*attachment.declared_size) : std::string("—"));
                    column(3, std::to_string(attachment.object) + " " + std::to_string(attachment.generation));
                    if (ImGui::TableSetColumnIndex(4) && ImGui::SmallButton(label("Extract…").c_str())) {
                        ExportRequest out;
                        out.suggested_name = attachment.filename.empty() ? std::string("attachment.bin") : attachment.filename;
                        out.pdf_attachment = attachment.key;
                        out.container = data.pdf_range;
                        request = std::move(out);
                    }
                });
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    return request;
}

// ---- Strings ---------------------------------------------------------------------------------

Request strings_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Strings", "Readable ASCII text runs of four characters or more: URLs, paths, messages, identifiers.");
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Extract strings", data.busy || range.length == 0)) request = AnalyzeRequest{AnalysisKind::triage, range};
    ImGui::SameLine();
    busy_line(data);
    if (!data.strings) {
        if (empty_page(cyui::icon::rename, "No strings yet",
                "Extraction also measures entropy, so both pages fill in at once.", "Extract strings", !data.busy)) {
            request = AnalyzeRequest{AnalysisKind::triage, range};
        }
        return request;
    }
    const auto& report = *data.strings;
    cyui::space(2.0f);
    cyui::searchField("string filter", f.string_filter.data(), static_cast<int>(f.string_filter.size()),
        message("Filter strings").c_str(), cyui::dp(260.0f));
    ImGui::SameLine();
    cyui::textDim("%s", message("Minimum length").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(cyui::dp(110.0f));
    ImGui::SliderInt("##minimum", &f.min_string_length, 4, 64);

    // Filter once per change, not every frame.
    const std::string query(f.string_filter.data());
    if (f.filtered_strings_source != &report || f.filtered_strings_query != query
        || f.filtered_strings_minimum != f.min_string_length || f.filtered_strings_count != report.hits.size()) {
        f.filtered_strings_source = &report;
        f.filtered_strings_query = query;
        f.filtered_strings_minimum = f.min_string_length;
        f.filtered_strings_count = report.hits.size();
        f.filtered_strings.clear();
        cyui::TextFilter filter;
        filter.query = query;
        for (std::size_t i = 0; i < report.hits.size(); ++i) {
            const auto& hit = report.hits[i];
            if (hit.bytes.length < static_cast<Offset>(f.min_string_length)) continue;
            const auto* category = string_category(hit.preview);
            if (filter.active() && !filter.matches(hit.preview, category ? message(category) : std::string{})) continue;
            f.filtered_strings.push_back(i);
        }
    }
    ImGui::SameLine();
    cyui::textDim("%s / %s", grouped(f.filtered_strings.size()).c_str(),
        (grouped(report.hits.size()) + (report.complete ? "" : "+")).c_str());
    if (!report.complete) notice("The result reached a configured limit.");
    if (f.filtered_strings.empty()) {
        dim(report.hits.empty() ? "No strings found." : "No row matches the filter.");
        return request;
    }
    const auto& p = cyui::palette();
    const Table table("strings", {"Offset", "Length", "Kind", "String"});
    table.rows(f.filtered_strings.size(), [&](std::size_t row) {
        const auto& hit = report.hits[f.filtered_strings[row]];
        if (ImGui::TableSetColumnIndex(0) && link_row((hex(hit.bytes.offset) + "##string").c_str())) reveal = hit.bytes;
        column(1, grouped(hit.bytes.length));
        if (ImGui::TableSetColumnIndex(2)) {
            if (const auto* category = string_category(hit.preview)) cyui::textColoured(p.info, "%s", message(category).c_str());
        }
        if (ImGui::TableSetColumnIndex(3)) {
            const cyui::ScopedFont mono(cyui::monoFont());
            text(hit.preview);
        }
    });
    return request;
}

// ---- Entropy ---------------------------------------------------------------------------------

Request entropy_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    Request request;
    page_header("Entropy", "Shannon entropy per window, from 0 to 8 bits per byte. Plain text sits around 4 to 5; above 7.5 the data is usually compressed or encrypted.");
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Measure entropy", data.busy || range.length == 0)) request = AnalyzeRequest{AnalysisKind::triage, range};
    ImGui::SameLine();
    busy_line(data);
    if (!data.entropy) {
        if (empty_page(cyui::icon::equalizer, "No entropy profile yet",
                "The profile shows where the evidence holds text, code, padding or packed data.", "Measure entropy", !data.busy)) {
            request = AnalyzeRequest{AnalysisKind::triage, range};
        }
        return request;
    }
    const auto& points = *data.entropy;
    if (points.empty()) {
        dim("No entropy windows.");
        return request;
    }
    const auto s = summarize(points);
    cyui::space(2.0f);
    if (cyui::beginProperties("entropy stats", 0.0f)) {
        char buffer[64];
        cyui::property(message("Average").c_str());
        std::snprintf(buffer, sizeof(buffer), "%.3f", s.average);
        text(buffer);
        cyui::property(message("Minimum / maximum").c_str());
        std::snprintf(buffer, sizeof(buffer), "%.3f / %.3f", s.minimum, s.maximum);
        text(buffer);
        cyui::property(message("Very high entropy (≥ 7.5)").c_str());
        std::snprintf(buffer, sizeof(buffer), "%.1f %%", s.high_share * 100);
        text(buffer);
        cyui::endProperties();
    }
    const auto avail = ImGui::GetContentRegionAvail();
    const auto chart_height = std::clamp(avail.y * 0.45f, cyui::dp(90.0f), cyui::dp(260.0f));
    if (auto clicked = entropy_chart("entropy", points, chart_height, state.selection(), data.source->size())) reveal = clicked;
    const auto regions = high_regions(points);
    cyui::sectionTitle((message("High-entropy regions") + " (" + std::to_string(regions.size()) + ")").c_str());
    if (regions.empty()) {
        dim("No region above 7.5 bits per byte.");
        return request;
    }
    const Table table("regions", {"Offset", "Size", "Mean entropy"});
    table.rows(regions.size(), [&](std::size_t index) {
        const auto& region = regions[index];
        if (ImGui::TableSetColumnIndex(0) && link_row((hex(region.bytes.offset) + "##region").c_str())) reveal = region.bytes;
        column(1, human_size(region.bytes.length));
        if (ImGui::TableSetColumnIndex(2)) ImGui::Text("%.3f", region.mean);
    });
    return request;
}

} // namespace cybinarylab::ui::detail
