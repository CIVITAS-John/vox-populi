// Ice visibility for the scene and the water reflection (#100). Synthetic cameras, no game files.
#include <cstring>
#include "c5r/ice/ice.h"
#include "c5r/water/water.h"
#include "testkit.h"

using namespace c5r;
using namespace c5r::ice;

namespace {

// Top-down orthographic view, 200 world units across.
Camera topDown(float x) {
    Camera cam;
    cam.view[0] = cam.view[5] = cam.view[10] = cam.view[15] = 1;
    cam.view[12] = -x;
    cam.proj[0] = cam.proj[5] = cam.proj[10] = 0.01f;
    cam.proj[15] = 1;
    return cam;
}

} // namespace

C5R_TEST(ice_wrap_seam) {
    FrameInputs in;
    in.worldWidth = 1000;
    in.wrapX = true;
    in.setCamera(topDown(480));
    CHECK(in.haveCullBox);
    const Chunk west = {{-490, -10, -470, 10}};
    float box[4];
    for (uint32_t k = 0; k < kMaxCopies; ++k) {
        copyCullBox(in, k, box);
        CHECK_EQ(chunkVisible(west, box), k == 1);
    }
}

C5R_TEST(ice_reflection_has_its_own_footprint) {
    FrameInputs scene;
    scene.setCamera(topDown(0));
    CHECK(scene.haveCullBox);
    const Chunk floe = {{-5, 115, 5, 125}};
    CHECK(!chunkVisible(floe, scene.cullBox));

    // The scene view is identity, so its projection is also its view-projection.
    water::ReflectionCamera r;
    CHECK_OK(water::reflectionCamera(scene.cam.proj, r));
    Camera camera;
    std::memcpy(camera.view, r.view, sizeof r.view);
    std::memcpy(camera.proj, r.proj, sizeof r.proj);
    FrameInputs reflection = scene;
    reflection.setCamera(camera);
    CHECK(reflection.haveCullBox);
    CHECK(chunkVisible(floe, reflection.cullBox));
    CHECK(!chunkVisible(floe, scene.cullBox));

    reflection.setCamera(Camera());
    CHECK(!reflection.haveCullBox);
}

C5R_TEST_MAIN
