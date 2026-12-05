#pragma once
#include <cymcp/insight.hpp>
#if CYMCP_INSIGHT_ENABLED
#include <CyInsightLib/CyInsight.hpp>
#include <cstdlib>
#include <iostream>
#endif

namespace cybinarylab::app {
// Declare before all producer objects; destruction follows their worker joins.
class ApplicationTrace {
#if CYMCP_INSIGHT_ENABLED
    cyi::Session session_;
#endif
public:
    ApplicationTrace() {
#if CYMCP_INSIGHT_ENABLED
        if (const auto* path = std::getenv("CYBINARYLAB_TRACE_FILE"); path && *path) {
            cyi::Config config;
            config.file = path;
            std::string error;
            if (!session_.Start(config, error)) std::cerr << "CyBinaryLab trace capture could not start\n";
        }
#endif
    }
};
}
