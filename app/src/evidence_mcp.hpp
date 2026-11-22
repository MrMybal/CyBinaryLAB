#pragma once

#include <cybinarylab/source.hpp>
#include <cymcp/core.hpp>

namespace cybinarylab::app {

struct McpEvidence {
    std::string id;
    std::string name;
    std::shared_ptr<const ByteSource> source;
};

[[nodiscard]] std::shared_ptr<cymcp::Registry> evidence_operations(std::vector<McpEvidence> files);

} // namespace cybinarylab::app
