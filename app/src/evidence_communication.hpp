#pragma once

#include "evidence_mcp.hpp"
#include "agent_gateway.hpp"

namespace cybinarylab::app {

// Owns the native CyToolsCore host and its read-only evidence scope.
class EvidenceCommunication {
public:
    explicit EvidenceCommunication(std::vector<McpEvidence> files, AgentOptions options = agent_options());
    ~EvidenceCommunication();

    EvidenceCommunication(const EvidenceCommunication&) = delete;
    EvidenceCommunication& operator=(const EvidenceCommunication&) = delete;

    void serve_mcp();
    [[nodiscard]] cymcp::Json operations();
    [[nodiscard]] cymcp::Json invoke(const std::string& operation, const cymcp::Json& parameters,
        const cymcp::Cancellation& cancellation);
    [[nodiscard]] static cymcp::Json native_info();

private:
    struct Host;
    std::unique_ptr<Host> host_;
};

} // namespace cybinarylab::app
