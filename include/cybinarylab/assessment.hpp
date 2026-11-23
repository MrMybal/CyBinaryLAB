#pragma once

#include <cybinarylab/executable.hpp>
#include <cybinarylab/models.hpp>

#include <vector>

namespace cybinarylab {

// Indicators that deserve a closer look in an inspected executable: writable and executable
// sections, packed (high-entropy) code, packer section names, an entry point outside the code,
// few imports, and imports grouped by capability (injection, anti-debugging, networking...).
// They are leads for an analyst, not a verdict: legitimate software raises some of them.
//
// Finding::code is a stable identifier ("wx-section", "packed-section", "packer-name",
// "entry-outside-code", "few-imports", "imports-injection", ...). Finding::score is in [0, 1].
[[nodiscard]] CYBINARYLAB_EXPORT std::vector<Finding> assess_executable(
    const ByteSource& source, const ExecutableInfo& executable, std::stop_token stop = {});

} // namespace cybinarylab
