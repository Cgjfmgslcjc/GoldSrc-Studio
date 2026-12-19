#pragma once

#include "goldsrc/bsp.hpp"
#include "goldsrc/renderer.hpp"

namespace goldsrc::renderer {

// Reconstructs renderable polygon surfaces directly from a GoldSrc BSP30.
// BSP compilation discards original brush grouping, so brush_index identifies
// the owning BSP model rather than claiming to restore original MAP brushes.
bool decompile_bsp(const bsp::Document& document, Mesh& out,
                   Error* error = nullptr,
                   const material::Library* materials = nullptr);

} // namespace goldsrc::renderer
