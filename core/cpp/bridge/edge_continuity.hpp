// SPDX-License-Identifier: MIT
#pragma once

// C++ half of core/ffi-kernel/src/kernel/edge_continuity.rs (mitcad#2521): the
// continuity across a body's edges for Continuity Analysis.

#include <cstdint>

#include "mitcad/geometry/shape.hpp"
#include "rust/cxx.h"

namespace mitcad::bridge {

// Shared with Rust; defined in the generated mitcad_bridge/kernel/edge_continuity.h.
struct ContinuityParams;
struct EdgeContinuityInfo;
struct NamedCircularRimInput;

// geometry::edge_continuity of the edges named and every edge of the faces
// named; every edge of the shape when neither names any. A name that finds
// no edge or face of the shape is an error.
rust::Vec<EdgeContinuityInfo> edge_continuity(const geometry::Shape& shape, rust::Slice<const rust::String> edges,
                                              rust::Slice<const rust::String> faces, const ContinuityParams& params);

// Read-only exact interface inspection; empty means unresolved. The body and
// revision are bound by the caller, not searched by the bridge.
rust::Vec<std::uint32_t> inspect_named_circular_rim(const geometry::Shape& shape,
                                                   const NamedCircularRimInput& input);

} // namespace mitcad::bridge
