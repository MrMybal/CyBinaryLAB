#include "case_file.hpp"

#include <cymcp/core.hpp>
#include <cyui/Locale.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace cybinarylab::app {
namespace {

std::string tr(const char* english) {
    return cyui::tr((std::string("cybinarylab.report.") + english).c_str(), english);
}

std::string html(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const auto c : text) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        default: out.push_back(c);
        }
    }
    return out;
}

std::string hex(Offset value) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "0x%llX", static_cast<unsigned long long>(value));
    return buffer;
}

std::string size_text(Offset bytes) {
    constexpr const char* units[]{"B", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), unit == 0 ? "%.0f %s" : "%.2f %s", value,
        cyui::tr((std::string("cybinarylab.ui.") + units[unit]).c_str(), units[unit]).c_str());
    return std::string(buffer) + " (" + std::to_string(bytes) + ")";
}

cymcp::Json to_json(const CaseFile& c) {
    auto bookmarks = cymcp::Json::array();
    for (const auto& b : c.bookmarks) {
        bookmarks.push_back({{"offset", b.bytes.offset}, {"length", b.bytes.length}, {"label", b.label}, {"note", b.note}});
    }
    auto journal = cymcp::Json::array();
    for (const auto& e : c.journal) journal.push_back({{"time", e.time}, {"action", e.action}, {"detail", e.detail}});
    return {{"format", "cybinarylab-case-v1"}, {"case_id", c.case_id}, {"examiner", c.examiner}, {"notes", c.notes},
        {"opened", c.opened}, {"bookmarks", bookmarks}, {"journal", journal}};
}

CaseFile from_json(const cymcp::Json& json) {
    CaseFile c;
    if (!json.is_object() || json.value("format", "") != "cybinarylab-case-v1") return c;
    c.case_id = json.value("case_id", "");
    c.examiner = json.value("examiner", "");
    c.notes = json.value("notes", "");
    c.opened = json.value("opened", "");
    if (const auto it = json.find("bookmarks"); it != json.end() && it->is_array()) {
        for (const auto& b : *it) {
            if (!b.is_object()) continue;
            c.bookmarks.push_back({{b.value("offset", Offset{}), b.value("length", Offset{1})}, b.value("label", ""),
                b.value("note", "")});
        }
    }
    if (const auto it = json.find("journal"); it != json.end() && it->is_array()) {
        for (const auto& e : *it) {
            if (e.is_object()) c.journal.push_back({e.value("time", ""), e.value("action", ""), e.value("detail", "")});
        }
    }
    return c;
}

} // namespace

std::string utc_now() {
    using namespace std::chrono;
    const auto now = floor<seconds>(system_clock::now());
    const auto day = floor<days>(now);
    const year_month_day date{day};
    const hh_mm_ss time{now - day};
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u %02lld:%02lld:%02lld UTC", static_cast<int>(date.year()),
        static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()), static_cast<long long>(time.hours().count()),
        static_cast<long long>(time.minutes().count()), static_cast<long long>(time.seconds().count()));
    return buffer;
}

void CaseStore::open(const Evidence& evidence) {
    case_ = {};
    file_.clear();
    error_.clear();
    if (!root_.empty()) {
        std::error_code code;
        auto canonical = std::filesystem::weakly_canonical(evidence.path, code);
        if (code) canonical = evidence.path;
        file_ = root_ / (cymcp::sha256(cymcp::path_utf8(canonical)) + ".json");
        if (std::filesystem::is_regular_file(file_, code)) {
            std::ifstream in(file_, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            case_ = from_json(cymcp::Json::parse(text.str(), nullptr, false));
        }
    }
    if (case_.opened.empty()) case_.opened = utc_now();
    log("Evidence opened", cymcp::path_utf8(evidence.path) + " (" + std::to_string(evidence.bytes ? evidence.bytes->size() : 0)
        + " bytes)");
}

void CaseStore::log(std::string action, std::string detail) {
    case_.journal.push_back({utc_now(), std::move(action), std::move(detail)});
    // Keep the timeline bounded: the oldest automatic entries go first.
    if (case_.journal.size() > 5000) case_.journal.erase(case_.journal.begin(), case_.journal.begin() + 500);
    save();
}

void CaseStore::apply(const ui::BookmarkRequest& request) {
    using Op = ui::BookmarkRequest::Operation;
    auto& list = case_.bookmarks;
    switch (request.operation) {
    case Op::add:
        list.push_back(request.bookmark);
        log("Bookmark added", request.bookmark.label + " " + hex(request.bookmark.bytes.offset) + " +"
            + std::to_string(request.bookmark.bytes.length));
        return;
    case Op::update:
        if (request.index >= list.size()) return;
        list[request.index] = request.bookmark;
        log("Bookmark edited", request.bookmark.label);
        return;
    case Op::remove:
        if (request.index >= list.size()) return;
        log("Bookmark deleted", list[request.index].label);
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(request.index));
        save();
        return;
    }
}

void CaseStore::apply(const ui::CaseRequest& request) {
    case_.case_id = request.case_id;
    case_.examiner = request.examiner;
    case_.notes = request.notes;
    save();
}

ui::CaseData CaseStore::view() const {
    return {case_.case_id, case_.examiner, case_.notes, case_.opened, case_.bookmarks, case_.journal};
}

void CaseStore::save() {
    if (file_.empty()) return;
    try {
        std::filesystem::create_directories(file_.parent_path());
        auto staged = file_;
        staged += ".part";
        {
            std::ofstream out(staged, std::ios::binary | std::ios::trunc);
            out << to_json(case_).dump(2);
            if (!out) throw std::runtime_error("Could not write the case file");
        }
        std::filesystem::rename(staged, file_);
        error_.clear();
    } catch (const std::exception& error) {
        error_ = error.what();
    }
}

// ---- Report ------------------------------------------------------------------------------------

std::string build_report(const ReportInput& input) {
    const auto& c = input.case_file;
    const auto& view = input.view;
    std::ostringstream o;
    const auto row = [&](const std::string& name, const std::string& value) {
        o << "<tr><th>" << html(name) << "</th><td>" << value << "</td></tr>\n";
    };
    const auto mono = [](std::string_view text) { return "<code>" + html(text) + "</code>"; };
    o << "<!doctype html><html lang=\"" << html(cyui::locale()) << "\"><head><meta charset=\"utf-8\">\n<title>"
      << html(tr("Forensic report")) << " — " << html(cymcp::path_utf8(input.evidence.path.filename())) << "</title>\n"
      << "<style>body{font:14px/1.5 'Segoe UI',system-ui,sans-serif;color:#1d2430;max-width:1000px;margin:32px auto;padding:0 24px}"
         "h1{font-size:24px;margin:0}h2{font-size:17px;border-bottom:2px solid #2f6fdb;padding-bottom:4px;margin-top:32px}"
         "table{border-collapse:collapse;width:100%;margin:8px 0}th,td{text-align:left;vertical-align:top;padding:4px 8px;"
         "border-bottom:1px solid #dde3ec}th{width:200px;color:#4a5568;font-weight:600}thead th{width:auto;background:#f2f5fa}"
         "code,pre{font:12px Consolas,'JetBrains Mono',monospace;word-break:break-all}pre{background:#f6f8fb;padding:6px;margin:4px 0;"
         "white-space:pre-wrap}.muted{color:#6b7686}.warn{color:#b45309}.tag{display:inline-block;background:#e8eefb;"
         "border-radius:4px;padding:0 6px;margin-right:4px;font-size:12px}@media print{body{margin:0}}</style></head><body>\n";
    o << "<h1>" << html(tr("Forensic report")) << "</h1>\n<p class=\"muted\">CyBinaryLab " << html(input.version) << " · "
      << html(tr("generated")) << " " << html(utc_now()) << "</p>\n";

    o << "<h2>" << html(tr("Case")) << "</h2><table>\n";
    row(tr("Case number"), html(c.case_id.empty() ? "—" : c.case_id));
    row(tr("Examiner"), html(c.examiner.empty() ? "—" : c.examiner));
    row(tr("Opened"), html(c.opened));
    o << "</table>\n";
    if (!c.notes.empty()) o << "<pre>" << html(c.notes) << "</pre>\n";

    o << "<h2>" << html(tr("Evidence")) << "</h2><table>\n";
    row(tr("File"), mono(cymcp::path_utf8(input.evidence.path)));
    if (view.source) row(tr("Size"), html(size_text(view.source->size())));
    row("MD5", view.md5.empty() ? html(tr("not computed")) : mono(view.md5));
    row("SHA-1", view.sha1.empty() ? html(tr("not computed")) : mono(view.sha1));
    row("SHA-256", view.sha256.empty() ? html(tr("not computed")) : mono(view.sha256));
    std::string formats;
    for (const auto& detection : view.identity) formats += "<span class=\"tag\">" + html(detection.format) + "</span>";
    row(tr("Identified format"), formats.empty() ? html(tr("no known signature at the start")) : formats);
    std::string pronom;
    for (const auto& format : view.pronom) {
        pronom += mono(format.puid) + " " + html(format.name + (format.version.empty() ? "" : " " + format.version)) + "<br>";
    }
    if (!pronom.empty()) row("PRONOM", pronom);
    o << "</table>\n<p class=\"muted\">" << html(tr("The evidence was opened read-only; digests cover the whole file."))
      << "</p>\n";

    o << "<h2>" << html(tr("Findings")) << "</h2>\n";
    bool any = false;
    if (view.signatures) {
        any = true;
        std::size_t validated = 0;
        for (const auto& hit : view.signatures->hits) validated += hit.verification == Verification::structure;
        o << "<p>" << view.signatures->hits.size() << " " << html(tr("file signatures")) << ", " << validated << " "
          << html(tr("with a validated structure")) << (view.signatures->complete ? "" : " (" + html(tr("limit reached")) + ")")
          << ".</p>\n";
        if (validated) {
            o << "<table><thead><tr><th>" << html(tr("Format")) << "</th><th>" << html(tr("Offset")) << "</th><th>"
              << html(tr("Size")) << "</th><th>" << html(tr("Detail")) << "</th></tr></thead>\n";
            std::size_t shown = 0;
            for (const auto& hit : view.signatures->hits) {
                if (hit.verification != Verification::structure || !hit.bytes || ++shown > 200) continue;
                o << "<tr><td>" << html(hit.format) << "</td><td>" << mono(hex(hit.bytes->offset)) << "</td><td>"
                  << html(size_text(hit.bytes->length)) << "</td><td>" << html(hit.detail) << "</td></tr>\n";
            }
            o << "</table>\n";
        }
    }
    if (view.entropy && !view.entropy->empty()) {
        any = true;
        double high = 0, total = 0;
        for (const auto& point : *view.entropy) {
            total += static_cast<double>(point.bytes.length);
            if (point.bits_per_byte >= 7.5) high += static_cast<double>(point.bytes.length);
        }
        char share[32];
        std::snprintf(share, sizeof(share), "%.1f %%", total > 0 ? 100.0 * high / total : 0.0);
        o << "<p>" << html(tr("Very high entropy (7.5 bits per byte or more)")) << ": " << share << ".</p>\n";
    }
    if (view.strings) {
        any = true;
        o << "<p>" << view.strings->hits.size() << " " << html(tr("readable strings")) << ".</p>\n";
    }
    if (view.executable && !view.executable->images.empty()) {
        any = true;
        const auto& image = view.executable->images.front();
        o << "<p>" << html(tr("Executable")) << ": " << html(image.architecture) << ", " << image.bits << " bits, "
          << image.sections.size() << " " << html(tr("sections")) << ", " << image.imports.size() << " " << html(tr("imports"))
          << ".</p>\n";
        if (!view.indicators.empty()) {
            o << "<ul>\n";
            for (const auto& indicator : view.indicators) o << "<li class=\"warn\">" << html(indicator.detail) << "</li>\n";
            o << "</ul>\n";
        }
    }
    if (view.rule_matches) {
        any = true;
        o << "<p>" << html(tr("Rules")) << " (" << html(view.rules_name) << "): " << view.rule_matches->matches.size() << " "
          << html(tr("matching rules")) << ".</p>\n";
        if (!view.rule_matches->matches.empty()) {
            o << "<table><thead><tr><th>" << html(tr("Rule")) << "</th><th>" << html(tr("Matches")) << "</th></tr></thead>\n";
            for (const auto& match : view.rule_matches->matches) {
                std::string where;
                for (std::size_t i = 0; i < match.strings.size() && i < 8; ++i) {
                    where += mono(match.strings[i].identifier + " @ " + hex(match.strings[i].bytes.offset)) + " ";
                }
                o << "<tr><td>" << html(match.rule) << "</td><td>" << where << "</td></tr>\n";
            }
            o << "</table>\n";
        }
    }
    if (view.partitions) {
        any = true;
        o << "<p>" << html(tr("Partition table")) << " " << (view.partitions->scheme == PartitionScheme::gpt ? "GPT" : "MBR")
          << ":</p><table><thead><tr><th>#</th><th>" << html(tr("Type")) << "</th><th>" << html(tr("Offset")) << "</th><th>"
          << html(tr("Size")) << "</th><th>" << html(tr("Name")) << "</th></tr></thead>\n";
        for (const auto& p : view.partitions->partitions) {
            o << "<tr><td>" << p.index << "</td><td>" << html(p.description.empty() ? p.type : p.description) << "</td><td>"
              << mono(hex(p.bytes.offset)) << "</td><td>" << html(size_text(p.sectors * view.partitions->sector_size))
              << "</td><td>" << html(p.name) << "</td></tr>\n";
        }
        o << "</table>\n";
    }
    if (view.volume) {
        any = true;
        std::size_t deleted = 0;
        for (const auto& entry : view.volume->entries) deleted += entry.deleted;
        o << "<p>" << html(view.volume->kind) << " " << html(view.volume->label) << ": " << view.volume->entries.size() << " "
          << html(tr("entries")) << ", " << deleted << " " << html(tr("deleted")) << ".</p>\n";
        if (deleted) {
            o << "<ul>\n";
            std::size_t shown = 0;
            for (const auto& entry : view.volume->entries) {
                if (entry.deleted && ++shown <= 200) {
                    o << "<li>" << mono(entry.path) << " — " << html(size_text(entry.size)) << "</li>\n";
                }
            }
            o << "</ul>\n";
        }
    }
    if (view.diff) {
        any = true;
        o << "<p>" << html(tr("Comparison")) << ": " << view.diff->hunks.size() << " " << html(tr("differences")) << ".</p>\n";
    }
    if (!any) o << "<p class=\"muted\">" << html(tr("No analysis was run.")) << "</p>\n";

    o << "<h2>" << html(tr("Bookmarks")) << "</h2>\n";
    if (c.bookmarks.empty()) o << "<p class=\"muted\">" << html(tr("None.")) << "</p>\n";
    for (const auto& bookmark : c.bookmarks) {
        o << "<h3>" << html(bookmark.label) << "</h3><p>" << mono(hex(bookmark.bytes.offset)) << " · "
          << html(size_text(bookmark.bytes.length)) << "</p>\n";
        if (!bookmark.note.empty()) o << "<p>" << html(bookmark.note) << "</p>\n";
        if (view.source && view.source->extent().contains(bookmark.bytes)) {
            try {
                const auto bytes = read_bytes(*view.source, {bookmark.bytes.offset, std::min<Offset>(bookmark.bytes.length, 64)}, 64);
                std::string dump;
                for (std::size_t i = 0; i < bytes.size(); ++i) {
                    char pair[4];
                    std::snprintf(pair, sizeof(pair), "%02X ", static_cast<unsigned>(bytes[i]));
                    dump += pair;
                    if (i % 16 == 15) dump += "\n";
                }
                o << "<pre>" << html(dump) << "</pre>\n";
            } catch (const std::exception&) {
            }
        }
    }

    o << "<h2>" << html(tr("Timeline")) << "</h2><table><thead><tr><th>" << html(tr("Time")) << "</th><th>" << html(tr("Action"))
      << "</th><th>" << html(tr("Detail")) << "</th></tr></thead>\n";
    for (const auto& entry : c.journal) {
        o << "<tr><td>" << html(entry.time) << "</td><td>"
          << html(cyui::tr((std::string("cybinarylab.ui.") + entry.action).c_str(), entry.action.c_str())) << "</td><td>"
          << html(entry.detail) << "</td></tr>\n";
    }
    o << "</table>\n</body></html>\n";
    return o.str();
}

void register_report_translations() {
    cyui::registerTranslations("fr", {
        {"cybinarylab.report.Forensic report", "Rapport d’analyse forensique"},
        {"cybinarylab.report.generated", "généré le"},
        {"cybinarylab.report.Case", "Dossier"},
        {"cybinarylab.report.Case number", "Numéro de dossier"},
        {"cybinarylab.report.Examiner", "Analyste"},
        {"cybinarylab.report.Opened", "Ouvert le"},
        {"cybinarylab.report.Evidence", "Preuve"},
        {"cybinarylab.report.File", "Fichier"},
        {"cybinarylab.report.Size", "Taille"},
        {"cybinarylab.report.not computed", "non calculé"},
        {"cybinarylab.report.Identified format", "Format identifié"},
        {"cybinarylab.report.no known signature at the start", "aucune signature connue au début"},
        {"cybinarylab.report.The evidence was opened read-only; digests cover the whole file.", "La preuve a été ouverte en lecture seule ; les empreintes portent sur le fichier entier."},
        {"cybinarylab.report.Findings", "Constats"},
        {"cybinarylab.report.file signatures", "signatures de fichiers"},
        {"cybinarylab.report.with a validated structure", "à la structure validée"},
        {"cybinarylab.report.limit reached", "limite atteinte"},
        {"cybinarylab.report.Format", "Format"},
        {"cybinarylab.report.Offset", "Offset"},
        {"cybinarylab.report.Detail", "Détail"},
        {"cybinarylab.report.Very high entropy (7.5 bits per byte or more)", "Entropie très élevée (7,5 bits par octet ou plus)"},
        {"cybinarylab.report.readable strings", "chaînes lisibles"},
        {"cybinarylab.report.Executable", "Exécutable"},
        {"cybinarylab.report.sections", "sections"},
        {"cybinarylab.report.imports", "imports"},
        {"cybinarylab.report.Rules", "Règles"},
        {"cybinarylab.report.matching rules", "règles correspondantes"},
        {"cybinarylab.report.Rule", "Règle"},
        {"cybinarylab.report.Matches", "Correspondances"},
        {"cybinarylab.report.Partition table", "Table de partitions"},
        {"cybinarylab.report.Type", "Type"},
        {"cybinarylab.report.Name", "Nom"},
        {"cybinarylab.report.entries", "entrées"},
        {"cybinarylab.report.deleted", "supprimées"},
        {"cybinarylab.report.Comparison", "Comparaison"},
        {"cybinarylab.report.differences", "différences"},
        {"cybinarylab.report.No analysis was run.", "Aucune analyse n’a été lancée."},
        {"cybinarylab.report.Bookmarks", "Signets"},
        {"cybinarylab.report.None.", "Aucun."},
        {"cybinarylab.report.Timeline", "Chronologie"},
        {"cybinarylab.report.Time", "Heure"},
        {"cybinarylab.report.Action", "Action"},
    });
}

} // namespace cybinarylab::app
