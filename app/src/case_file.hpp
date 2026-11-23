#pragma once

#include "session.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace cybinarylab::app {

struct CaseFile {
    std::string case_id;
    std::string examiner;
    std::string notes;
    std::string opened;
    std::vector<ui::Bookmark> bookmarks;
    std::vector<ui::JournalEntry> journal;
};

// The case of the open evidence: kept in `root`, one JSON file per evidence path, saved on
// every change so a crash loses nothing. The evidence itself is never written.
class CaseStore {
public:
    void set_root(std::filesystem::path root) { root_ = std::move(root); }
    // Loads (or starts) the case of `evidence` and records the opening in its timeline.
    void open(const Evidence& evidence);
    void log(std::string action, std::string detail);
    void apply(const ui::BookmarkRequest& request);
    void apply(const ui::CaseRequest& request);
    [[nodiscard]] ui::CaseData view() const;
    [[nodiscard]] const CaseFile& data() const noexcept { return case_; }
    // Last persistence error, empty when the case is saved.
    [[nodiscard]] const std::string& error() const noexcept { return error_; }

private:
    void save();

    std::filesystem::path root_;
    std::filesystem::path file_;
    CaseFile case_;
    std::string error_;
};

[[nodiscard]] std::string utc_now();

struct ReportInput {
    const CaseFile& case_file;
    const Evidence& evidence;
    const ui::WorkspaceData& view;
    std::string_view version;
};

// A self-contained HTML report in the interface language, printable to PDF from a browser.
[[nodiscard]] std::string build_report(const ReportInput& input);

void register_report_translations();

} // namespace cybinarylab::app
