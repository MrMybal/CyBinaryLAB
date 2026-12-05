#include "evidence_communication.hpp"
#include "cytools_schemas.hpp"

#include <cytools/c_api.h>
#include <cymcp/insight.hpp>

#include <algorithm>
#include <ctime>
#include <map>

namespace cybinarylab::app {
namespace {

using cymcp::Clock;
using cymcp::Error;
using cymcp::Json;
using namespace std::chrono_literals;

constexpr auto principal = "cybinarylab-local";
constexpr auto tool_id = "cybinarylab";
constexpr auto backend = "native";
constexpr std::size_t session_limit = 32;
constexpr std::size_t job_limit = 128;
constexpr auto max_job_time = 300s;

Json decode_chunks(const auto& chunks) {
    std::string text;
    for (const auto chunk : chunks) text.append(chunk);
    return Json::parse(text);
}

// CyBinaryLab supplies only its fixed operation catalogue and the pinned Core schemas.
// Expand their local, acyclic JSON Pointers for the SDK's fail-closed schema validator.
Json sdk_schema(Json schema, const Json& root, unsigned depth = 0) {
    if (depth > 48) throw Error("InvalidSchema", "Schema references or nesting exceed the host limit");
    if (!schema.is_object()) return schema;
    schema.erase("$id");
    schema.erase("$defs");
    for (auto& [key, value] : schema.items()) {
        if (key == "properties") {
            for (auto& child : value) child = sdk_schema(child, root, depth + 1);
        } else if (key == "allOf" || key == "anyOf" || key == "oneOf") {
            for (auto& child : value) child = sdk_schema(child, root, depth + 1);
        } else if (key == "items" || key == "additionalProperties" || key == "not" ||
            key == "if" || key == "then" || key == "else") {
            value = sdk_schema(value, root, depth + 1);
        }
    }
    if (!schema.contains("$ref")) return schema;
    const auto ref = schema.at("$ref").get<std::string>();
    if (!ref.starts_with("#/")) throw Error("InvalidSchema", "Expected a local schema pointer");
    schema.erase("$ref");
    auto target = sdk_schema(root.at(Json::json_pointer(ref.substr(1))), root, depth + 1);
    if (schema.empty()) return target;
    return {{"allOf", Json::array({std::move(schema), std::move(target)})}};
}

struct Contracts {
    Json request;
    Json job = decode_chunks(cytools_schemas::job);
    Json parameters = Json::object();

    Contracts() {
        const auto wire = decode_chunks(cytools_schemas::requests);
        for (const auto& entry : wire.at("allOf")) {
            const auto method = entry.at("if").at("properties").at("method").at("const").get<std::string>();
            parameters[method] = entry.at("then").at("properties").at("params");
        }
        request = sdk_schema(wire, wire);
    }
};

const Contracts& contracts() {
    static const Contracts value;
    return value;
}

Json unwrap(Json reply) {
    if (reply.contains("error")) {
        const auto& error = reply.at("error");
        throw Error(error.at("code").get<std::string>(), error.at("message").get<std::string>());
    }
    return std::move(reply.at("result"));
}

std::string timestamp() {
    const auto now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char text[24]{};
    std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return text;
}

Json job_error(const std::string& code, const std::string& message) {
    return {{"code", code}, {"message", message}, {"recoverable", false}};
}

bool pending(const Json& job) {
    const auto& state = job.at("state");
    return state == "Queued" || state == "Running" || state == "Cancelling";
}

Clock::duration job_duration(const Json& parameters, const char* name) {
    const auto seconds = parameters.value(name, 120.0);
    if (seconds > std::chrono::duration<double>(max_job_time).count()) {
        throw Error("InvalidParameters", std::string(name) + " can be at most 300 seconds");
    }
    return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
}

} // namespace

struct EvidenceCommunication::Host {
    struct Session {
        Json record;
        Clock::duration retention;
        Clock::time_point expires;
    };
    struct Job {
        Json record;
        cymcp::Cancellation cancellation;
    };

    AgentOptions options;
    std::shared_ptr<cymcp::Registry> evidence;
    Json descriptor;
    std::mutex mutex;
    std::map<std::string, Session> sessions;
    std::map<std::string, std::shared_ptr<Job>> jobs;
    // The executor joins before evidence and job state are destroyed.
    cymcp::Executor executor{2, job_limit};
    std::unique_ptr<void, decltype(&cytools_communication_destroy)> native{nullptr, cytools_communication_destroy};

    explicit Host(std::vector<McpEvidence> files, AgentOptions settings)
        : options(std::move(settings)), evidence(evidence_operations(std::move(files))) {
        const auto info = EvidenceCommunication::native_info();
        if (info.at("cymcp") != cymcp::version || info.at("insight") != bool(CYMCP_INSIGHT_ENABLED))
            throw Error("ConfigurationError", "CyToolsCommunication and the application require the same CyMCPSDK version and shared tracing runtime");
        if (options.code_mode && !info.at("codeMode").get<bool>())
            throw Error("Unsupported", "CyToolsCommunication was built without Code Mode");
        const auto platform = cymcp::platform_id();
        const auto separator = platform.find('-');
        descriptor = {{"schemaVersion", 1}, {"protocolVersion", "1.0"}, {"id", tool_id}, {"name", "CyBinaryLab"},
            {"description", "Read-only static analysis of explicitly opened evidence"},
            {"version", CYBINARYLAB_APP_VERSION}, {"license", "MIT"}, {"operations", Json::array()},
            {"platforms", Json::array({{{"os", platform.substr(0, separator)},
                {"architecture", platform.substr(separator + 1)}, {"status", "Experimental"}}})},
            {"concurrency", {{"policy", "Concurrent"}, {"maxWorkers", 2}}},
            {"backends", Json::array({{{"id", backend}, {"name", "Native C++20"}, {"models", Json::array()}}})}};
        evidence->add({"ai_communication_status", "Report the loaded native communication versions and evidence catalogue",
            {{"type", "object"}, {"properties", {{"includeOperations", {{"type", "boolean"}}}}},
                {"additionalProperties", false}}, {{"type", "object"}}, true,
            [this](const Json& args, const cymcp::CallContext&) {
                Json result{{"native", EvidenceCommunication::native_info()}, {"transport", "stdio"},
                    {"evidenceAccess", "explicitly opened sources only"}, {"taskOutputs", "in-memory JSON"}};
                if (args.value("includeOperations", false)) result["operations"] = descriptor.at("operations");
                return result;
            }, {}});
        for (auto operation : evidence->describe()) {
            operation["id"] = operation.at("name");
            operation["permissions"] = Json::array();
            operation["supportedBackends"] = Json::array({backend});
            operation["resourceRequirements"] = {{"cpuThreads", 1}, {"networkRequired", false}};
            operation["canRunAsync"] = true;
            operation["canCancel"] = true;
            descriptor["operations"].push_back(std::move(operation));
        }
        native.reset(cytools_communication_create(&Host::callback, this));
        if (!native) throw Error("ConfigurationError", "Cannot create the CyToolsCore communication host");
        const auto configuration = Json{{"command", "configure_gateway"}, {"options", options.native_config}}.dump();
        (void)unwrap(Json::parse(cytools_communication_call(native.get(), configuration.c_str())));
    }

    ~Host() {
        {
            std::lock_guard lock(mutex);
            for (auto& entry : jobs) entry.second->cancellation.cancel();
        }
        native.reset();
    }

    static const char* callback(const char* text, void* self) noexcept {
        thread_local std::string result;
        try {
            result = static_cast<Host*>(self)->on_request(Json::parse(text)).dump();
            return result.c_str();
        } catch (...) {
            return R"({"error":{"code":"InternalError","message":"Native evidence callback failed"}})";
        }
    }

    Json native_call(const char* command, Json request = Json::object()) const {
        const auto text = Json{{"command", command}, {"request", std::move(request)}}.dump();
        return unwrap(Json::parse(cytools_communication_call(native.get(), text.c_str())));
    }

    Json sdk(const char* name, Json arguments) const {
        return native_call("sdk", {{"method", "invoke"}, {"name", name}, {"arguments", std::move(arguments)}})
            .at("result");
    }

    Json on_request(const Json& message) {
        CYMCP_INSIGHT_SCOPE("CyBinaryLab/NativeRequest");
        try {
            const auto& method = message.at("method");
            if (method == "$read_document") {
                const auto document = std::ranges::find(options.documents,
                    message.at("uri").get<std::string>(), &cymcp::Resource::uri);
                if (document == options.documents.end()) throw Error("AccessDenied", "Document is outside the configured scope");
                const auto bytes = document->read(message.at("offset"), message.at("length"), {});
                return {{"result", std::vector<unsigned char>(bytes.begin(), bytes.end())}};
            }
            if (method == "$bootstrap") return {{"result", {{"principal", principal}, {"accessProfile", "free"}}}};
            if (method == "$schemas") {
                return {{"result", {{"requests", contracts().parameters}, {"job", contracts().job}}}};
            }
            if (method == "$check_schema" || method == "$validate") {
                const auto& root = message.at("schema");
                const auto schema = sdk_schema(root, root);
                if (method == "$check_schema") cymcp::check_schema(schema);
                else cymcp::validate(message.at("value"), schema);
                return {{"result", nullptr}};
            }
            if (method == "$request") {
                const auto& wire = message.at("request");
                Json result{{"protocolVersion", "1.0"}, {"id", wire.value("id", Json())}};
                try {
                    if (message.at("principal") != principal) throw Error("AccessDenied", "Unknown evidence scope");
                    cymcp::validate(wire, contracts().request);
                    result["result"] = dispatch(wire.at("method").get<std::string>(), wire.at("params"));
                } catch (const Error& error) {
                    result["error"] = job_error(error.code, error.what());
                }
                return {{"result", std::move(result)}};
            }
            throw Error("AccessDenied", "This application enables only local evidence communication");
        } catch (const Error& error) {
            return {{"error", job_error(error.code, error.what())}};
        }
    }

    void forget_session(const std::string& id) {
        std::erase_if(jobs, [&id](const auto& entry) {
            if (entry.second->record.at("sessionId") != id) return false;
            entry.second->cancellation.cancel();
            return true;
        });
        sessions.erase(id);
    }

    Json create_session(const Json& params) {
        if (!params.value("temporary", true)) throw Error("Unsupported", "Only temporary tasks are available");
        if (sessions.size() >= session_limit) throw Error("Busy", "Finish an active task before opening another");
        const auto id = cymcp::random_token(16);
        const auto seconds = params.value("retentionSeconds", 3600.0);
        const auto retention = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
        Json record{{"sessionId", id}, {"clientId", principal}, {"createdAt", timestamp()},
            {"temporary", true}, {"closed", false}, {"retentionSeconds", seconds}};
        sessions.emplace(id, Session{record, retention, Clock::now() + retention});
        return record;
    }

    Session& session(const std::string& id) {
        const auto it = sessions.find(id);
        if (it == sessions.end()) throw Error("AccessDenied", "Evidence task unavailable");
        return it->second;
    }

    std::shared_ptr<Job> find_job(const Json& params) {
        const auto it = jobs.find(params.at("jobId").get<std::string>());
        if (it == jobs.end()) throw Error("AccessDenied", "Evidence job unavailable");
        return it->second;
    }

    void validate_operation(const Json& params, const Json& parameters) const {
        const auto selected_backend = params.value("backendId", std::string());
        if ((!selected_backend.empty() && selected_backend != backend) ||
            !params.value("modelId", std::string()).empty()) {
            throw Error("Unsupported", "Evidence jobs use the native backend without a model");
        }
        const auto operation = evidence->describe(params.at("operationId").get<std::string>());
        cymcp::validate(parameters, operation.at("inputSchema"));
    }

    void analyze(const std::shared_ptr<Job>& job, const std::string& operation, const Json& parameters,
        Clock::time_point queue_deadline, Clock::duration execution_time) {
        CYMCP_INSIGHT_SCOPE("CyBinaryLab/Analyze");
        Json output;
        Json error;
        const char* state = "Completed";
        try {
            {
                std::lock_guard lock(mutex);
                job->cancellation.check();
                if (Clock::now() >= queue_deadline) throw Error("Timeout", "Evidence job expired in the queue");
                job->record["state"] = "Running";
                job->record["startedAt"] = timestamp();
            }
            cymcp::CallContext context;
            context.principal = principal;
            context.cancellation = job->cancellation.child();
            context.cancellation.deadline = Clock::now() + execution_time;
            output = evidence->invoke(operation, parameters, context);
        } catch (const Error& failure) {
            state = failure.code == "Cancelled" ? "Cancelled" : "Failed";
            error = job_error(failure.code, failure.what());
        } catch (const std::exception&) {
            state = "Failed";
            error = job_error("InternalError", "Evidence analysis failed");
        }
        std::lock_guard lock(mutex);
        // Cancellation wins if it arrived while the worker was handing back its result.
        if (job->cancellation.cancelled()) {
            state = "Cancelled";
            output = nullptr;
            error = job_error("Cancelled", "Evidence analysis cancelled");
        }
        job->record["state"] = state;
        job->record["finishedAt"] = timestamp();
        job->record["outputs"] = std::move(output);
        job->record["error"] = std::move(error);
        if (job->record["state"] == "Completed") job->record["progress"]["percent"] = 100;
    }

    Json submit(const Json& params) {
        const auto id = params.at("sessionId").get<std::string>();
        session(id);
        if (params.value("priority", std::string("Normal")) != "Normal") {
            throw Error("Unsupported", "Evidence jobs support Normal priority");
        }
        if (jobs.size() >= job_limit) throw Error("Busy", "Finish a task to release its evidence jobs");
        const auto operation = params.at("operationId").get<std::string>();
        const auto& parameters = params.at("parameters");
        validate_operation(params, parameters);
        const auto queue_deadline = Clock::now() + job_duration(params, "queueTimeout");
        const auto execution_time = job_duration(params, "executionTimeout");
        const auto job_id = cymcp::random_token(16);
        auto job = std::make_shared<Job>();
        job->record = {{"jobId", job_id}, {"sessionId", id}, {"clientId", principal}, {"toolId", tool_id},
            {"workspaceId", "local"}, {"operationId", operation}, {"backendId", backend},
            {"parameters", parameters}, {"priority", "Normal"}, {"state", "Queued"}, {"createdAt", timestamp()},
            {"progress", {{"percent", 0}}}, {"visibility", "Owner"}, {"outputs", nullptr}, {"error", nullptr}};
        jobs.emplace(job_id, job);
        try {
            executor.post([this, job, operation, parameters, queue_deadline, execution_time] {
                analyze(job, operation, parameters, queue_deadline, execution_time);
            });
        } catch (...) {
            jobs.erase(job_id);
            throw;
        }
        return job->record;
    }

    Json dispatch(const std::string& method, const Json& params) {
        if (method == "DescribeTool") return descriptor;
        if (method == "ListOperations") return descriptor.at("operations");
        if (method == "DescribeOperation") {
            for (const auto& operation : descriptor.at("operations")) {
                if (operation.at("id") == params.at("operationId")) return operation;
            }
            throw Error("UnknownOperation", "Unknown evidence operation");
        }
        if (method == "ListBackends") return descriptor.at("backends");
        if (method == "GetCapabilities" || method == "ListModels") return Json::array();
        if (method == "EstimateResources" || method == "CanRun") {
            const Json estimate{{"cpuThreads", 1}, {"networkRequired", false}};
            try {
                validate_operation(params, params.value("parameters", Json::object()));
            } catch (const Error& error) {
                if (method == "EstimateResources") throw;
                return {{"status", error.code}, {"canRun", false}, {"message", error.what()}};
            }
            if (method == "EstimateResources") return estimate;
            return {{"status", "CanRun"}, {"canRun", true}, {"estimate", estimate},
                {"platformStatus", "Experimental"}, {"suggestions", Json::array()}};
        }
        if (method == "ImportFile" || method == "ExportJob" || method == "ShareJob") {
            throw Error("AccessDenied", "Evidence scope and job visibility are set by the application");
        }

        std::lock_guard lock(mutex);
        const auto now = Clock::now();
        for (auto it = sessions.begin(); it != sessions.end();) {
            if (it->second.expires <= now) forget_session((it++)->first);
            else ++it;
        }
        if (method == "GetRuntimeStatus") {
            return {{"toolId", tool_id}, {"status", "Ready"}, {"activeTasks", sessions.size()},
                {"jobs", jobs.size()}, {"native", EvidenceCommunication::native_info()}};
        }
        if (method == "CreateSession") return create_session(params);
        if (method == "KeepTaskAlive" || method == "FinishTask" || method == "CloseSession") {
            const auto id = params.at("sessionId").get<std::string>();
            auto& current = session(id);
            if (method == "KeepTaskAlive") {
                current.expires = now + current.retention;
                return current.record;
            }
            if (!params.value("cancelRunning", false) && std::ranges::any_of(jobs, [&id](const auto& entry) {
                const auto& job = entry.second->record;
                return job.at("sessionId") == id && pending(job);
            })) throw Error("Busy", "Evidence task still owns active jobs");
            auto result = current.record;
            result["closed"] = true;
            forget_session(id);
            return result;
        }
        if (method == "SubmitJob") return submit(params);
        if (method == "GetJob") return find_job(params)->record;
        if (method == "CancelJob") {
            const auto job = find_job(params);
            if (pending(job->record)) {
                job->cancellation.cancel();
                job->record["state"] = "Cancelling";
            }
            return job->record;
        }
        if (method == "ListJobs") {
            Json result = Json::array();
            for (const auto& entry : jobs) result.push_back(entry.second->record);
            return result;
        }
        throw Error("Unsupported", "This control is unavailable for local evidence analysis");
    }
};

EvidenceCommunication::EvidenceCommunication(std::vector<McpEvidence> files, AgentOptions options)
    : host_(std::make_unique<Host>(std::move(files), std::move(options))) {}

EvidenceCommunication::~EvidenceCommunication() = default;

void EvidenceCommunication::serve_mcp() {
    (void)host_->native_call("serve_mcp");
}

Json EvidenceCommunication::native_info() {
    return Json::parse(cytools_native_info());
}

Json EvidenceCommunication::operations() {
    auto descriptor = unwrap(host_->native_call("dispatch",
        {{"protocolVersion", "1.0"}, {"id", 0}, {"method", "DescribeTool"}, {"params", Json::object()}}));
    return std::move(descriptor.at("operations"));
}

Json EvidenceCommunication::invoke(const std::string& operation, const Json& parameters,
    const cymcp::Cancellation& cancellation) {
    CYMCP_INSIGHT_SCOPE("CyBinaryLab/Invoke");
    cancellation.check();
    const auto session = host_->sdk("cy_begin_task", Json::object()).at("sessionId").get<std::string>();
    try {
        auto job = host_->sdk(("op_" + operation).c_str(), {{"sessionId", session}, {"parameters", parameters}});
        const auto id = job.at("jobId").get<std::string>();
        while (pending(job)) {
            cancellation.check();
            std::this_thread::sleep_for(10ms);
            job = host_->sdk("cy_get_job", {{"jobId", id}});
        }
        cancellation.check();
        if (job.at("state") != "Completed") (void)unwrap(job);
        (void)host_->sdk("cy_finish_task", {{"sessionId", session}});
        return std::move(job.at("outputs"));
    } catch (...) {
        try { (void)host_->sdk("cy_finish_task", {{"sessionId", session}, {"cancelRunning", true}}); }
        catch (...) { /* CyToolsCore also finishes tasks when the host closes. */ }
        throw;
    }
}

} // namespace cybinarylab::app
