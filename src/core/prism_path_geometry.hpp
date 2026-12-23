#ifndef LUMICE_PRISM_PATH_GEOMETRY_HPP_
#define LUMICE_PRISM_PATH_GEOMETRY_HPP_

#include <vector>

#include "core/scene_values.hpp"
#include "core/shared/prism_path_shared.h"

namespace lumice {
class Crystal;
struct WlEntry;

// Common regular-prism geometry and Snell-radical preconditions. No corridor
// aspect-ratio restriction: the parallel-face integral does not use bounds.
const char* CheckRegularPrism(const CrystalParam& param, const Crystal& crystal, const std::vector<WlEntry>& pool,
                              float& height);

// Literal side-entry sequence, 2-7 labels in [1,8], checked by the caller.
// The output must be zero-initialized. Bounds only propose; tracing owns hits.
bool UnfoldPrismPath(const std::vector<IdType>& path, const Crystal& crystal, prism::Path& out);

}  // namespace lumice
#endif  // LUMICE_PRISM_PATH_GEOMETRY_HPP_
