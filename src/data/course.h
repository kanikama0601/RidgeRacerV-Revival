#pragma once
#include <cstdint>
#include <algorithm>
#include <vector>

#include "data/mesh.h"

namespace rrv {

struct Course {
    struct Range { uint32_t first, count, vertex, vertexEnd; };  // of indices, and the vertices they span
    struct Block {
        std::vector<Range> ranges;  // page * kLayers + layer
        Vec3 centre;
        float radius = 0;
    };
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Block> blocks;
    TexturePool textures;
    int sections = 0;
    int firstPoint = 0;  // driving-line point where section 0 begins
    int sectionOf(int point, int points) const {
        return std::min(((point - firstPoint) % points + points) % points / 20, sections - 1);
    }
    // Sky dome around the camera, unit-ish size: the colour gradient, then clouds.
    std::vector<Vertex> sky;
    uint32_t skyGradient = 0;  // the first vertices (a triangle list) are untextured
    int cloudPage = -1;
    Vec3 horizon{0.6f, 0.7f, 0.8f};
    // Baked visibility: the blocks seen from a section looking in one of 8 directions.
    std::vector<std::vector<uint16_t>> visible;  // section * 8 + octant

    struct Stats { uint32_t strips = 0, instances = 0, skipped = 0, badUv = 0; } stats;

    bool load(const std::vector<uint8_t>& file);
    int pages() const { return int(textures.pages.size()); }
};

}  // namespace rrv
