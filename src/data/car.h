#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"

namespace rrv {

class Disc;

struct Car {
    struct Part { std::vector<Vertex> vertices; std::vector<uint16_t> indices; };
    Part body, glass, wheel[4], disc[4];  // car space: origin on the rear axle, -z ahead; disc: glowing brakes
    Vec3 wheelPos[4];        // front left, front right, rear left, rear right
    std::vector<uint8_t> info;  // the model's measurements, for Vehicle::setup
    Page bodyTex, glassTex, wheelTex;

    static constexpr int kModels = 18;
    static constexpr int kVariants = 3;
    bool load(Disc& disc, int model, int variant = 0);  // variant: livery, paint and rims
};

}  // namespace rrv
