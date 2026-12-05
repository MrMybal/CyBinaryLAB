#pragma once

#include <cymcp/resources.hpp>

namespace cybinarylab::app {

// Host configuration only. No configuration or file paths are accepted from an agent.
struct AgentOptions {
    bool code_mode = false;
    bool direct_mcp = false;
    cymcp::ToolGatewayOptions gateway;
    std::vector<cymcp::Resource> documents;
    cymcp::Json native_config = cymcp::Json::object();
};

// Empty path uses CYBINARYLAB_GATEWAY_CONFIG, or the application defaults (Code Mode when compiled, bundled documentation).
[[nodiscard]] AgentOptions agent_options(const std::filesystem::path& config = {});
[[nodiscard]] AgentOptions agent_options(const cymcp::Json&, const std::filesystem::path& base);
[[nodiscard]] std::string agent_operation_name(const std::string&);

struct AgentGateway {
    std::shared_ptr<const cymcp::Registry> tools;
    std::shared_ptr<cymcp::ResourceRegistry> resources;
};

// The original registry remains the authority for schemas, policy and cancellation.
[[nodiscard]] AgentGateway agent_gateway(std::shared_ptr<const cymcp::Registry>, const AgentOptions&);

} // namespace cybinarylab::app
