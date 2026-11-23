#include "detail.hpp"

namespace cybinarylab::ui::detail {
namespace {

int resize_string(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* value = static_cast<std::string*>(data->UserData);
        value->resize(static_cast<std::size_t>(data->BufTextLen));
        data->Buf = value->data();
    }
    return 0;
}

constexpr const char* example_rules = R"(// Examples of the YARA subset CyBinaryLab understands. Edit them or load your own file.

rule embedded_executable : pe {
    meta:
        description = "A Windows executable header that is not at the start of the evidence"
    strings:
        $dos = "This program cannot be run in DOS mode"
    condition:
        #dos > 1 or ($dos and not $dos in (0..1024))
}

rule base64_executable : encoded {
    meta:
        description = "A Base64-encoded Windows executable"
    strings:
        $mz = "TVqQAAMAAAAEAAAA"
    condition:
        $mz
}

rule powershell_encoded_command : script {
    strings:
        $shell = "powershell" nocase
        $enc1 = "-enc " nocase
        $enc2 = "-encodedcommand" nocase
    condition:
        $shell and any of ($enc*)
}

rule office_macros : document {
    strings:
        $project = "vbaProject.bin"
        $stream = "_VBA_PROJECT" wide
    condition:
        any of them
}

rule private_key_material : secret {
    strings:
        $rsa = "-----BEGIN RSA PRIVATE KEY-----"
        $ssh = "-----BEGIN OPENSSH PRIVATE KEY-----"
        $pkcs8 = "-----BEGIN PRIVATE KEY-----"
    condition:
        any of them
}

rule url_shorteners : network {
    strings:
        $a = "bit.ly/" nocase
        $b = "tinyurl.com/" nocase
        $c = "pastebin.com/raw" nocase
    condition:
        any of them
}
)";

} // namespace

bool input_string(const char* id, std::string& value, const char* hint, ImGuiInputTextFlags flags) {
    if (value.capacity() < 16) value.reserve(16);
    return ImGui::InputTextWithHint(id, hint ? hint : "", value.data(), value.capacity() + 1,
        flags | ImGuiInputTextFlags_CallbackResize, resize_string, &value);
}

bool input_multiline(const char* id, std::string& value, ImVec2 size, ImGuiInputTextFlags flags) {
    if (value.capacity() < 16) value.reserve(16);
    return ImGui::InputTextMultiline(id, value.data(), value.capacity() + 1, size,
        flags | ImGuiInputTextFlags_CallbackResize, resize_string, &value);
}

std::string dos_time_text(std::uint32_t value) {
    const auto time = value & 0xffffu;
    const auto date = value >> 16;
    const auto month = (date >> 5) & 15;
    const auto day = date & 31;
    if (date == 0 || month < 1 || month > 12 || day < 1) return "—";
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u %02u:%02u:%02u", 1980 + (date >> 9), month, day, time >> 11,
        (time >> 5) & 63, (time & 31) * 2);
    return buffer;
}

// ---- Case --------------------------------------------------------------------------------------

Request case_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    const auto& c = data.case_file;
    page_header("Case", "Case details, bookmarks on byte ranges, notes and the timeline of everything done with this evidence. Export the report to share the findings.");
    if (!f.case_loaded) {
        f.case_loaded = true;
        f.case_id = c.case_id;
        f.examiner = c.examiner;
        f.notes = c.notes;
    }
    if (cyui::iconTextButton(cyui::icon::exportFile, label("Export report…").c_str(), cyui::Variant::primary)) {
        request = HostAction::export_report;
    }
    cyui::tooltip(message("An HTML report with the evidence identity, digests, findings, bookmarks and timeline.").c_str());
    ImGui::SameLine();
    {
        const auto selection = state.selection();
        const cyui::ScopedDisabled disabled(!selection);
        if (cyui::iconTextButton(cyui::icon::flag, label("Bookmark the selection").c_str()) && selection) {
            request = BookmarkRequest{BookmarkRequest::Operation::add, 0,
                {*selection, message("Bookmark") + " " + std::to_string(c.bookmarks.size() + 1), {}}};
        }
        cyui::tooltip(message("Ctrl+B in any page").c_str());
    }
    cyui::space(4.0f);

    const auto commit_case = [&] {
        if (ImGui::IsItemDeactivatedAfterEdit()) request = CaseRequest{f.case_id, f.examiner, f.notes};
    };
    if (cyui::beginProperties("case details", 130.0f)) {
        cyui::property(message("Case number").c_str());
        ImGui::SetNextItemWidth(-1);
        input_string("##case", f.case_id, message("For example 2026-0042").c_str());
        commit_case();
        cyui::property(message("Examiner").c_str());
        ImGui::SetNextItemWidth(-1);
        input_string("##examiner", f.examiner, message("Name of the analyst").c_str());
        commit_case();
        cyui::property(message("Opened").c_str());
        text(c.opened.empty() ? std::string("—") : std::string(c.opened));
        cyui::property(message("Notes").c_str());
        input_multiline("##notes", f.notes, ImVec2(-1, cyui::dp(54.0f)));
        commit_case();
        cyui::endProperties();
    }

    const auto bookmarks_label = message("Bookmarks") + " (" + std::to_string(c.bookmarks.size()) + ")";
    const auto journal_label = message("Timeline") + " (" + std::to_string(c.journal.size()) + ")";
    const char* tabs[]{bookmarks_label.c_str(), journal_label.c_str()};
    cyui::segmented("case tabs", tabs, 2, &f.case_tab, cyui::dp(320.0f));
    if (f.case_tab == 1) {
        if (c.journal.empty()) {
            dim("Nothing recorded yet.");
            return request;
        }
        const Table table("journal", {"Time", "Action", "Detail"});
        table.rows(c.journal.size(), [&](std::size_t row) {
            const auto& entry = c.journal[c.journal.size() - 1 - row]; // Newest first.
            if (ImGui::TableSetColumnIndex(0)) cyui::textDim("%s", entry.time.c_str());
            column(1, message(entry.action.c_str()));
            if (ImGui::TableSetColumnIndex(2)) text(entry.detail);
        });
        return request;
    }

    if (c.bookmarks.empty()) {
        dim("Select bytes and press Ctrl+B, or right-click them in a hex view, to bookmark them.");
        return request;
    }
    if (f.bookmark && *f.bookmark >= c.bookmarks.size()) f.bookmark.reset();
    if (f.bookmark && f.bookmark_seen != *f.bookmark) {
        f.bookmark_seen = *f.bookmark;
        f.bookmark_label = c.bookmarks[*f.bookmark].label;
        f.bookmark_note = c.bookmarks[*f.bookmark].note;
    }
    const auto editor = f.bookmark ? cyui::dp(118.0f) : 0.0f;
    {
        const Table table("bookmarks", {"Label", "Offset", "Length", "Note"}, -editor);
        table.rows(c.bookmarks.size(), [&](std::size_t index) {
            const auto& bookmark = c.bookmarks[index];
            if (ImGui::TableSetColumnIndex(0) && link_row((bookmark.label + "###bookmark").c_str(), f.bookmark == index)) {
                f.bookmark = index;
                reveal = bookmark.bytes;
            }
            column(1, hex(bookmark.bytes.offset));
            column(2, grouped(bookmark.bytes.length));
            if (ImGui::TableSetColumnIndex(3)) cyui::textDim("%s", bookmark.note.c_str());
        });
    }
    if (f.bookmark) {
        const auto index = *f.bookmark;
        if (cyui::beginProperties("bookmark editor", 130.0f)) {
            cyui::property(message("Label").c_str());
            ImGui::SetNextItemWidth(-1);
            input_string("##label", f.bookmark_label);
            cyui::property(message("Note").c_str());
            input_multiline("##note", f.bookmark_note, ImVec2(-1, cyui::dp(40.0f)));
            cyui::endProperties();
        }
        if (cyui::primaryButton(label("Save the bookmark").c_str())) {
            request = BookmarkRequest{BookmarkRequest::Operation::update, index,
                {c.bookmarks[index].bytes, f.bookmark_label, f.bookmark_note}};
        }
        ImGui::SameLine();
        if (cyui::dangerButton(label("Delete").c_str())) {
            request = BookmarkRequest{BookmarkRequest::Operation::remove, index, c.bookmarks[index]};
            f.bookmark.reset();
            f.bookmark_seen = ~std::size_t{0};
        }
    }
    return request;
}

// ---- Rules -------------------------------------------------------------------------------------

Request rules_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    if (!f.rules_initialized) {
        f.rules_initialized = true;
        f.rules_text = example_rules;
        f.rules_name = "examples.yar";
    }
    page_header("Rules", "Match YARA rules against the evidence. CyBinaryLab supports the common subset: text and hex strings with wildcards and jumps, counts, offsets and conditions. Any other construct is reported as an error.");
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Run rules", data.busy || range.length == 0 || f.rules_text.empty())) {
        request = RulesRequest{range, f.rules_text, f.rules_name};
    }
    ImGui::SameLine();
    if (cyui::button(label("Load rules…").c_str())) request = HostAction::load_rules;
    ImGui::SameLine();
    if (cyui::ghostButton(label("Restore the examples").c_str())) {
        f.rules_text = example_rules;
        f.rules_name = "examples.yar";
    }
    ImGui::SameLine();
    busy_line(data);
    cyui::textFaint("%s", f.rules_name.c_str());
    const auto avail = ImGui::GetContentRegionAvail();
    const auto editor = data.rule_matches ? std::max(cyui::dp(110.0f), avail.y * 0.45f) : avail.y;
    {
        const cyui::ScopedFont mono(cyui::monoFont());
        input_multiline("##rules", f.rules_text, ImVec2(-1, editor), ImGuiInputTextFlags_AllowTabInput);
    }
    if (!data.rule_matches) return request;
    const auto& result = *data.rule_matches;
    std::size_t strings = 0;
    for (const auto& match : result.matches) strings += match.strings.size();
    if (result.matches.empty()) {
        notice("No rule matched.", cyui::Tone::success);
        return request;
    }
    cyui::textDim("%zu %s · %zu %s%s", result.matches.size(), message(result.matches.size() == 1 ? "rule matched" : "rules matched").c_str(),
        strings, message("string matches").c_str(), result.complete ? "" : "+");
    if (!result.complete) notice("The result reached a configured limit.");
    struct Row {
        const RuleMatch* match;
        const RuleStringMatch* string;
    };
    std::vector<Row> rows;
    for (const auto& match : result.matches) {
        if (match.strings.empty()) rows.push_back({&match, nullptr});
        for (const auto& hit : match.strings) rows.push_back({&match, &hit});
    }
    const Table table("rule matches", {"Rule", "Tags", "String", "Offset", "Length"});
    table.rows(rows.size(), [&](std::size_t index) {
        const auto& row = rows[index];
        const bool first = index == 0 || rows[index - 1].match != row.match;
        if (ImGui::TableSetColumnIndex(0)) {
            if (link_row(((first ? row.match->rule : std::string()) + "##rule").c_str()) && row.string) reveal = row.string->bytes;
        }
        if (first && ImGui::TableSetColumnIndex(1)) {
            std::string tags;
            for (const auto& tag : row.match->tags) tags += (tags.empty() ? "" : " ") + tag;
            cyui::textDim("%s", tags.c_str());
        }
        if (!row.string) return;
        if (ImGui::TableSetColumnIndex(2)) {
            const cyui::ScopedFont mono(cyui::monoFont());
            text(row.string->identifier);
        }
        column(3, hex(row.string->bytes.offset));
        column(4, grouped(row.string->bytes.length));
    });
    return request;
}

// ---- Volumes -----------------------------------------------------------------------------------

Request volumes_page(WorkspaceState& state, const WorkspaceData& data, std::optional<Range>& reveal) {
    auto& f = Access::fields(state);
    Request request;
    page_header("Volumes", "Partition tables (MBR and GPT) of disk images, and the files of FAT12, FAT16 and FAT32 volumes, deleted entries included. NTFS, exFAT and ext4 are not read yet.");
    const auto range = scope_bar(state, data);
    ImGui::SameLine();
    if (action_button("Read the partition table", data.busy, !data.partitions)) {
        request = AnalyzeRequest{AnalysisKind::partitions, data.source->extent()};
    }
    ImGui::SameLine();
    if (action_button("Read a FAT file system", data.busy || range.length < 512, false)) request = VolumeRequest{range};
    cyui::tooltip(message("Reads the boot sector at the start of the scope: the whole file, or a selected partition.").c_str());
    ImGui::SameLine();
    busy_line(data);

    if (data.partitions) {
        const auto& table = *data.partitions;
        cyui::sectionTitle((std::string(table.scheme == PartitionScheme::gpt ? "GPT" : "MBR") + "  ·  "
            + std::to_string(table.partitions.size()) + " " + message("partitions")
            + (table.disk_guid.empty() ? std::string() : "  ·  " + table.disk_guid)).c_str());
        const auto height = data.volume ? -1.0f : 0.0f;
        const Table partitions("partitions", {"#", "Type", "Start", "Size", "Name", ""}, height,
            std::min<std::size_t>(6, table.partitions.size() + 1));
        partitions.rows(table.partitions.size(), [&](std::size_t index) {
            const auto& partition = table.partitions[index];
            if (ImGui::TableSetColumnIndex(0) && link_row((std::to_string(partition.index) + "##partition").c_str())) {
                reveal = Range{partition.bytes.offset, std::max<Offset>(1, std::min<Offset>(partition.bytes.length, 512))};
            }
            if (ImGui::TableSetColumnIndex(1)) {
                text(partition.description.empty() ? partition.type : partition.description);
                if (partition.bootable) {
                    ImGui::SameLine();
                    cyui::badge(message("BOOT").c_str(), cyui::Tone::accent);
                }
                if (partition.logical) {
                    ImGui::SameLine();
                    cyui::badge(message("LOGICAL").c_str(), cyui::Tone::neutral);
                }
                if (partition.truncated) {
                    ImGui::SameLine();
                    cyui::badge(message("TRUNCATED").c_str(), cyui::Tone::warning);
                }
            }
            column(2, hex(partition.bytes.offset));
            column(3, human_size(partition.sectors * table.sector_size));
            column(4, partition.name);
            if (ImGui::TableSetColumnIndex(5) && partition.bytes.length >= 512) {
                const cyui::ScopedDisabled disabled(data.busy);
                if (ImGui::SmallButton(label("Open files").c_str())) request = VolumeRequest{partition.bytes};
            }
        });
    } else if (data.partitions_scanned) {
        dim("No partition table at the start of the evidence.");
    }

    if (!data.volume) {
        if (!data.partitions && !data.partitions_scanned) {
            empty_page(cyui::icon::folder, "No volume read yet",
                "Read the partition table of a disk image, then open the files of a FAT partition. For a single volume, read its file system directly.");
        }
        return request;
    }
    const auto& volume = *data.volume;
    cyui::space(4.0f);
    std::size_t deleted = 0;
    for (const auto& entry : volume.entries) deleted += entry.deleted;
    cyui::badge(volume.kind.c_str(), cyui::Tone::accent);
    ImGui::SameLine();
    cyui::textDim("%s  ·  %s %s  ·  %zu %s  ·  %zu %s", volume.label.empty() ? message("(no label)").c_str() : volume.label.c_str(),
        human_size(volume.bytes_per_cluster).c_str(), message("clusters").c_str(), volume.entries.size(),
        message("entries").c_str(), deleted, message("deleted").c_str());
    if (!volume.complete) notice("The walk stopped at a configured limit.");
    cyui::searchField("volume filter", f.volume_filter.data(), static_cast<int>(f.volume_filter.size()),
        message("Filter by path").c_str(), cyui::dp(260.0f));
    ImGui::SameLine();
    ImGui::Checkbox(label("Deleted only").c_str(), &f.deleted_only);
    cyui::TextFilter query;
    query.query = f.volume_filter.data();
    std::vector<std::size_t> rows;
    for (std::size_t i = 0; i < volume.entries.size(); ++i) {
        const auto& entry = volume.entries[i];
        if (f.deleted_only && !entry.deleted) continue;
        if (query.active() && !query.matches(entry.path)) continue;
        rows.push_back(i);
    }
    const Table table("fat entries", {"Path", "Size", "Modified", "State", ""});
    table.rows(rows.size(), [&](std::size_t row) {
        const auto& entry = volume.entries[rows[row]];
        if (ImGui::TableSetColumnIndex(0)) {
            const auto shown = (entry.directory ? entry.path + "/" : entry.path) + "##entry";
            if (link_row(shown.c_str()) && !entry.extents.empty()) reveal = entry.extents.front();
        }
        column(1, entry.directory ? std::string("—") : human_size(entry.size));
        column(2, dos_time_text(entry.modified_dos));
        if (ImGui::TableSetColumnIndex(3)) {
            if (entry.deleted) cyui::badge(message("DELETED").c_str(), cyui::Tone::warning);
            else if (!entry.chain_complete) cyui::badge(message("PARTIAL").c_str(), cyui::Tone::warning);
        }
        if (ImGui::TableSetColumnIndex(4) && !entry.directory && !entry.extents.empty()) {
            if (ImGui::SmallButton(label("Export…").c_str())) {
                ExportRequest out;
                out.extents = entry.extents;
                out.suggested_name = entry.name.empty() ? std::string("file.bin") : entry.name;
                request = std::move(out);
            }
        }
    });
    return request;
}

} // namespace cybinarylab::ui::detail
