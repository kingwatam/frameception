#pragma once

#include <string>

namespace frameception {

// Feasibility probe for the open-svpflow C API (see windows/README.md).
// plugin_dir may be empty to auto-detect beside the executable.
// Returns a process exit code: 0 = probe completed, 1 = load/setup error,
// 2 = completed but success criteria were not met.
int run_svp_probe(std::wstring const& plugin_dir);

}  // namespace frameception
