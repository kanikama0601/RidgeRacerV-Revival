#pragma once
#include <cstdint>
#include <algorithm>
#include <vector>

#include "data/boards.h"
#include "data/mesh.h"

namespace rrv {

class GsMem;

struct Course {
    struct Range { uint32_t first, count, vertex, vertexEnd; };  // of indices, and the vertices they span
    // A street lamp's glare at night.
    struct Glare {
        Vec3 at;
        uint8_t r, g, b, a, star;
        float seen;
        int hidBlock = -1;  // what hid it last: the block and the first index of the triangle
        uint32_t hidAt = 0;
    };
    static constexpr float kGlareNearer = 4;  // metres: what is closer to a lamp does not hide it
    // A vertex's alpha from here on: opaque, and where the shader moves it by the distance, as
    // x + 5 y + 25 z, each 0 to 4 for -1 to 1.
    static constexpr int kOutwards = 129;
    struct Block {
        std::vector<Range> ranges;  // page * kLayers + layer
        std::vector<Glare> glares;
        Vec3 centre;
        float radius = 0;
    };
    // What a mirroring vertex has besides: its place in the reflected picture, seen from
    // straight below, and the point whose direction from the camera shifts that picture.
    struct Mirror { float u, v; Vec3 from; };

    std::vector<Vertex> vertices;
    std::vector<Mirror> mirrors;  // of the first vertices
    Page mirrorTex;
    std::vector<uint32_t> indices;
    std::vector<Block> blocks;
    TexturePool textures;
    Boards boards;  // none where the course is only looked at
    int sections = 0;
    int firstPoint = 0;  // driving-line point where section 0 begins
    int sectionOf(int point, int points) const {
        return std::min(((point - firstPoint) % points + points) % points / 20, sections - 1);
    }
    // Sky dome around the camera, unit-ish size, as triangle lists: the colour gradient,
    // the clouds, the sun's glow.
    std::vector<Vertex> sky;
    uint32_t skyClouds = 0, skySun = 0;  // where those begin
    int cloudPage = -1;
    // Baked visibility: the blocks seen from a section looking in one of 8 directions.
    std::vector<std::vector<uint16_t>> visible;  // section * 8 + octant

    // Finds out which glares of these blocks can be seen, some of them each frame.
    void watchGlares(Vec3 eye, Vec3 ahead, float reach, const std::vector<uint16_t>& seenBlocks);

    struct Stats { uint32_t strips = 0, instances = 0, skipped = 0, badUv = 0; } stats;

    bool load(const std::vector<uint8_t>& file, const Boards::Source* signs = nullptr);
    bool loadParts(const uint8_t* geo, size_t geoSize, const uint8_t* skyData, size_t skySize, const GsMem& gs);
    int pages() const { return int(textures.pages.size()); }

private:
    bool crosses(Vec3 from, Vec3 d, uint32_t triangle) const;
    float clearView(Vec3 from, Vec3 to, const std::vector<uint16_t>& in, Glare& g) const;  // 0..1
    std::vector<Vec3> solid_;  // the vertices' places, where there are glares to hide
    struct Box { uint32_t first, count; bool holes; Vec3 lo, hi; };  // of indices
    std::vector<std::vector<Box>> boxes_;  // by block, to find what a line may hit
    Vec3 watchedFrom_;
    int sinceCut_ = 0;
    size_t turn_ = 0;
};

}  // namespace rrv
