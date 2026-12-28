// SPDX-License-Identifier: GPL-3.0-only
//
// X-Men vs. Street Fighter: the fighters' shadows and what the game draws as a mesh, half there (video/see_through.h).
// Only the picture: the game runs the same. The shadows are objects of colour set 08 (xmvsf.h, kShadowSet), but so are the
// sparks of some moves and Gambit's face where the characters are chosen: they are told by their tiles, the ovals' ends at
// 1F1AA-1F1C3 and what is between them, 1D334 (from the object lists of the movies' fights).
#include "xmvsf.h"

#include "machine.h"
#include "../../../video/see_through.h"

namespace cps2recomp {

void SeeThroughBeforeFrame(Machine &machine) {
    static constexpr auto kShadow = [](uint32_t tile, uint16_t attributes) {
        return (attributes & 0x1F) == xmvsf::kShadowSet && ((tile >= 0x1F1AA && tile <= 0x1F1C3) || tile == 0x1D334);
    };
    machine.video.seeThrough = FeatureOn("soft_shadows") ? +kShadow : nullptr;
    machine.video.SetSmoothMeshes(FeatureOn("smooth_meshes"));
}

void RegisterSeeThrough() {
    // (Magneto: his rays and dots are drawn as they came, though parts of them look like a mesh)
    native_video::MeshTiles::LeftAlone() = {{0x37EF0, 0x3BC7F}};
    TheGame().features.push_back({"soft_shadows", "Display", "See-through shadows",
                                  "The fighters' shadows are half see-through: the floor is seen under them. The board can only draw them solid.",
                                  kFeatureEnhanced});
    TheGame().features.push_back({"smooth_meshes", "Display", "Real transparency",
                                  "What the game draws as a mesh of dots, to look see-through, is drawn whole and really half see-through.",
                                  kFeatureEnhanced});
}

} // namespace cps2recomp
