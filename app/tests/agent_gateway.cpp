#include "agent_gateway.hpp"
#include "evidence_mcp.hpp"
#include <cymcp/insight.hpp>
#if CYMCP_INSIGHT_ENABLED
#include <CyInsightLib/Trace.hpp>
#endif
#include <algorithm>
#include <atomic>
#include <fstream>
#include <future>
#include <iostream>
#include <set>

using namespace cybinarylab;
using namespace cybinarylab::app;
using cymcp::Json;

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<class F> void denied(F call) {
    bool failed = false;
    try { call(); } catch (const cymcp::Error&) { failed = true; }
    check(failed, "Expected the operation to be denied");
}
struct Temporary {
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("cybinarylab-agent-" + cymcp::random_token(16));
    Temporary() { std::filesystem::create_directory(path); }
    ~Temporary() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
};

#if CYMCP_INSIGHT_ENABLED
struct Trace : cyi::TraceVisitor {
    std::set<std::string> sites;
    void Site(const cyi::SiteInfo& site) override { sites.insert(site.name); }
    void Event(const cyi::TraceEvent& event) override {
        check(event.payload.empty(), "Trace leaked a payload");
        check(event.text.find("CYBINARYLAB_PRIVATE_PAYLOAD") == std::string::npos, "Trace leaked application content");
    }
};
void check_trace(const std::filesystem::path& file) {
    Trace visitor;
    cyi::TraceSummary summary;
    std::string error;
    check(cyi::ReadTrace(cymcp::path_utf8(file), visitor, summary, error, false), error.c_str());
    check(summary.complete && !summary.dropped && !summary.scope_errors, "Incomplete or invalid shared trace");
    check(std::ranges::any_of(visitor.sites, [](const auto& name) { return name.starts_with("CyBinaryLab/"); }), "Application scopes absent");
    check(std::ranges::any_of(visitor.sites, [](const auto& name) { return name.starts_with("CyMCP."); }), "SDK scopes absent");
    for (const auto& name : visitor.sites) check(name.find("CYBINARYLAB_PRIVATE_PAYLOAD") == std::string::npos, "Dynamic scope label");
    std::ifstream input(file, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(input), {}};
    check(bytes.find("CYBINARYLAB_PRIVATE_PAYLOAD") == std::string::npos, "Trace leaked arguments, scripts, links or results");
}
#endif

void run(bool code_mode, const std::filesystem::path& directory) {
    const Bytes data{'M', 'Z', 0, 't', 'e', 's', 't'};
    auto evidence = evidence_operations({{"e1", "CYBINARYLAB_PRIVATE_PAYLOAD.bin", std::make_shared<MemorySource>(data)}});
    std::atomic_int calls{};
    auto operations = std::make_shared<cymcp::Registry>(cymcp::Policy([](const auto& context, const auto&, const auto&) {
        return context.principal == "owner" ? cymcp::Decision::allow : cymcp::Decision::deny;
    }));
    for (const auto& entry : evidence->describe()) {
        const auto name = entry.at("name").get<std::string>();
        operations->add({agent_operation_name(name), entry.at("description"), entry.at("inputSchema"), entry.at("outputSchema"), true,
            [evidence, name, &calls](const auto& args, const auto& context) { ++calls; return evidence->invoke(name, args, context); }, {}});
    }
    const auto doc = directory / "guide.md";
    { std::ofstream out(doc); out << "CYBINARYLAB_PRIVATE_PAYLOAD\n"; }
    auto options = agent_options(Json{{"codeMode", code_mode}, {"documentation", Json::array({
        {{"id", "ai"}, {"title", "Agent guide"}, {"uri", "app://docs/ai"}, {"kind", "ai"}, {"format", "markdown"}},
        {{"id", "manual"}, {"title", "Manual"}, {"uri", "https://example.test/CYBINARYLAB_PRIVATE_PAYLOAD"}, {"format", "cydoc"}},
        {{"id", "pdf"}, {"title", "PDF"}, {"uri", "https://example.test/manual.pdf"}, {"format", "pdf"}}
    })}, {"resources", {{"app://docs/ai", "guide.md"}}}}, directory);
    options.gateway.page_size = 1;
    // Removing after configuration proves neither startup nor metadata discovery read the file.
    std::filesystem::remove(doc);
    const auto gateway = agent_gateway(operations, options);
    cymcp::CallContext owner;
    owner.principal = "owner";
    const auto call = [&](const char* name, Json args) { return gateway.tools->invoke(name, args, owner); };
    check(gateway.tools->describe().size() == (code_mode ? 6u : 5u), "Bootstrap exposed the full API");
    check(gateway.tools->describe().dump().find("example.test") == std::string::npos, "Documentation leaked into bootstrap");
    auto groups = call("cy_tools_search", {{"view", "categories"}});
    check(groups.at("total_functions") == operations->describe().size(), "Category counts lost functions");
    std::size_t sum = 0;
    for (;;) {
        sum += groups.at("categories")[0].at("functions").get<std::size_t>();
        if (!groups.contains("nextCursor")) break;
        groups = call("cy_tools_search", {{"view", "categories"}, {"cursor", groups.at("nextCursor")}});
    }
    check(sum == operations->describe().size(), "Paginated category totals are incorrect");
    auto tools = call("cy_tools_search", {{"category", "evidence"}, {"query", "bytes"}});
    check(tools.at("tools")[0].at("name") == "evidence.read_bytes", "Category/description search failed");
    check(!tools.at("tools")[0].contains("inputSchema"), "Search loaded a full schema");
    const auto schema = call("cy_tools_describe", {{"name", "evidence.read_bytes"}});
    check(schema.dump().find("inputSchema") != std::string::npos, "Schema not discoverable");
    const Json header{{"evidence", "e1"}, {"offset", 0}, {"length", 2}};
    auto result = call("cy_tools_call", {{"name", "evidence.read_bytes"}, {"arguments", header}});
    check(result.at("hex") == "4d5a", "Single evidence call failed");
    denied([&] { (void)call("cy_tools_call", {{"name", "evidence.read_bytes"}, {"arguments", {{"path", "arbitrary"}}}}); });
    cymcp::CallContext outsider;
    outsider.principal = "outsider";
    denied([&] { (void)gateway.tools->invoke("cy_tools_call", {{"name", "evidence.read_bytes"}, {"arguments", header}}, outsider); });
    auto cancelled = owner;
    cancelled.cancellation = {};
    cancelled.cancellation.cancel();
    denied([&] { (void)gateway.tools->invoke("cy_tools_call", {{"name", "evidence.read_bytes"}, {"arguments", header}}, cancelled); });

    const auto before = calls.load();
    const Json grep{{"text", "e"}, {"ignore_case", true}, {"limit", 1}, {"context_lines", 1}};
    auto page = call("cy_tools_call", {{"name", "evidence.list"}, {"arguments", Json::object()}, {"grep", grep}});
    const auto uri = page.at("resource").at("uri");
    check(!page.at("matches").empty(), "Native grep returned no lines");
    check(page.at("matches")[0].contains("before") && page.at("matches")[0].contains("after"), "Grep context absent");
    int pages = 1;
    while (page.contains("nextCursor")) {
        auto query = grep;
        query["uri"] = uri;
        query["cursor"] = page.at("nextCursor");
        page = call("cy_resources_grep", query);
        check(++pages < 30, "Grep pagination failed to terminate");
    }
    check(pages > 1 && calls == before + 1, "Grep replayed the evidence operation");
    denied([&] { (void)gateway.tools->invoke("cy_resources_read", {{"uri", uri}}, outsider); });
    auto docs = call("cy_tools_search", {{"view", "documentation"}, {"kind", "ai"}});
    check(docs.at("documentation")[0].at("readable") == true, "Configured resource absent");
    auto manual = call("cy_tools_search", {{"view", "documentation"}, {"query", "cydoc"}});
    check(manual.at("documentation")[0].at("readable") == false, "Index implicitly downloaded a link");
    docs = call("cy_tools_search", {{"view", "documentation"}});
    check(docs.at("total_documents") == 3 && docs.contains("nextCursor"), "Documentation pagination missing");
    (void)call("cy_tools_search", {{"view", "documentation"}, {"cursor", docs.at("nextCursor")}});
    { std::ofstream out(doc); out << "CYBINARYLAB_PRIVATE_PAYLOAD\n"; }
    check(call("cy_resources_read", {{"uri", "app://docs/ai"}}).dump().find("CYBINARYLAB_PRIVATE_PAYLOAD") != std::string::npos, "Lazy document read failed");
    { std::ofstream out(doc); out << "changed"; }
    check(call("cy_resources_read", {{"uri", "app://docs/ai"}}).dump().find("CYBINARYLAB_PRIVATE_PAYLOAD") != std::string::npos, "Document snapshot changed between reads");
#ifdef CYBINARYLAB_HAS_CODE_MODE
    if (code_mode) {
        const auto chain = call("cy_tools_execute", {{"code", R"(
          // CYBINARYLAB_PRIVATE_PAYLOAD: source must never enter a trace.
          const inventory = await tools.call('evidence.list', {});
          const header = await tools.call('evidence.read_bytes', {evidence:inventory.evidence[0].id,offset:0,length:2});
          return {hex:header.hex, marker:input.marker};
        )"}, {"input", {{"marker", "CYBINARYLAB_PRIVATE_PAYLOAD"}}}});
        check(chain.at("calls") == 2 && chain.at("result").at("hex") == "4d5a", "Code Mode API chain failed");
        denied([&] { (void)gateway.tools->invoke("cy_tools_execute", {{"code",
            "return await tools.call('evidence.read_bytes',{evidence:'e1',offset:0,length:2});"}}, outsider); });
        const auto filtered = call("cy_tools_execute", {{"code", "return (await tools.call('evidence.list', {}, {grep:{text:'size',limit:1,context_lines:1}})).matches;"}});
        check(!filtered.at("result").empty(), "Native grep in VM failed");
        check(call("cy_tools_execute", {{"code", "return [typeof require,typeof process,typeof fetch];"}}).at("result") == Json::array({"undefined", "undefined", "undefined"}), "Host runtime leaked into VM");
        auto worker = [&] { return call("cy_tools_execute", {{"code", "return (await tools.call('evidence.read_bytes',{evidence:'e1',offset:0,length:2})).hex;"}}); };
        auto a = std::async(std::launch::async, worker), b = std::async(std::launch::async, worker);
        check(a.get().at("result") == "4d5a" && b.get().at("result") == "4d5a", "Parallel VM execution failed");
    }
#endif
}
}

int main(int argc, char** argv) {
    try {
#if CYMCP_INSIGHT_ENABLED
        if (argc == 3 && std::string_view(argv[1]) == "--check-trace") { check_trace(argv[2]); return 0; }
#else
        (void)argc; (void)argv;
#endif
        Temporary temporary;
#if CYMCP_INSIGHT_ENABLED
        cyi::Session session;
        cyi::Config config;
        config.file = cymcp::path_utf8(temporary.path / "agent.cytrace");
        std::string error;
        check(session.Start(config, error), error.c_str());
#endif
        run(false, temporary.path);
#ifdef CYBINARYLAB_HAS_CODE_MODE
        run(true, temporary.path);
#else
        denied([&] { (void)agent_options(Json{{"codeMode", true}}, temporary.path); });
#endif
#if CYMCP_INSIGHT_ENABLED
        session.Stop();
        check_trace(temporary.path / "agent.cytrace");
#endif
        std::cout << "Agent discovery, categories, grep, documentation, policies and execution passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
