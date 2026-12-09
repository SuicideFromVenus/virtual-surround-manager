#pragma once

#include "profile.h"
#include <string>

namespace graph_builder {

struct Result {
    bool ok = false;
    std::string module_args; // SPA JSON for libpipewire-module-filter-chain
    std::string error;
};

//
// Builds the filter-chain module arguments for a profile.
// hrir_path is only needed for the "hrir" chain. channels must be "5.1" or "7.1".
//
Result build(const Profile &profile,
             const std::string &hrir_path,
             const std::string &channels,
             const std::string &capture_node_name,
             const std::string &playback_node_name);

} // namespace graph_builder
