#pragma once
#include <cstdint>
#include <vector>

#include "data/gsmem.h"
#include "data/mesh.h"
#include "math3.h"
#include "render/renderer.h"

namespace rrv {

struct Course;
class Disc;

// All binary assets for the real-time 3D Opening Demo (R5.ALL files 896 & 897 + ELF tables).
struct OpeningData {
    struct Submesh {
        uint16_t type = 0;  // 0 = rigid, 1 = skinned (chunks)
        uint16_t bone = 0;  // rigid bone index (3 = Ai head)
        int texPage = 0;    // index into dynPages
        std::vector<Vec3> pos;
        std::vector<Vec3> norm;
        struct UV { float u = 0, v = 0; };
        std::vector<UV> uv;
        struct TriVert { uint16_t p = 0, n = 0, t = 0; };
        std::vector<TriVert> tris;  // 3 entries per triangle
        struct Chunk {
            int16_t bones[4]{-1, -1, -1, -1};
            uint16_t nV = 0;
            uint32_t vStart = 0;
            uint32_t posOff = 0;   // byte offset of this chunk's vertices, relative to the submesh pos base
            uint32_t normOff = 0;  // byte offset of this chunk's normals, relative to the submesh norm base
            std::vector<uint8_t> weights;  // nV * 4
        };
        std::vector<Chunk> chunks;
    };

    struct Model {
        std::vector<Submesh> submeshes;
    };

    struct MorphTarget {
        uint16_t submesh = 0;
        std::vector<Vec3> pos;
        std::vector<Vec3> norm;
    };

    struct ClothTarget {
        uint16_t submesh = 0;
        uint32_t nV = 0;
        uint32_t nFrames = 0;
        std::vector<uint16_t> times;  // key times relative to the start of this cut
        std::vector<Vec3> pos;   // nFrames * nV
        std::vector<Vec3> norm;  // nFrames * nV
    };

    struct FzPart {
        std::vector<MorphTarget> morphs;
        std::vector<ClothTarget> cloth;
    };

    struct Skeleton {
        int nBones = 0;
        std::vector<int16_t> parents;
        std::vector<int16_t> transFlags;
        std::vector<Vec3> restTrans;
        std::vector<Vec3> bindPos;
    };

    struct Anim {
        int nBones = 0;
        int nFrames = 0;
        int nTrans = 0;
        std::vector<Vec3> rots;   // nFrames * nBones (radians in [-pi, pi])
        std::vector<Vec3> trans;  // nFrames * nTrans
    };

    struct CamFrame {
        Vec3 eye, at, up;
        float zoom = 675.f;
    };
    struct CamTrack {
        std::vector<CamFrame> frames;
    };

    struct MorphTimeline {
        int frames[8]{};
        int parts[8]{};  // 0897 part numbers (4..35), mapped to fzParts[p - 4]
    };

    struct ScriptOp {
        uint16_t op = 0;   // 0=TEX_A, 1=TEX_B, 2=MASK, 3=CITY, 4=SET_CUT, 5=RUN_CUT, 6=END
        uint16_t arg = 0;
    };

    struct SpriteSpec {
        float u = 0, v = 0, w = 0, h = 0;
        float cx = 0, cy = 0;
        float scrX = 0, scrY = 0;
        int delay = 0;
        int page = 0;
    };

    struct Intertitle {
        int duration = 120;
        std::vector<Page> pages;  // cropped to each sprite, including fractional UVs
        std::vector<SpriteSpec> sprites;  // trailing sprites are dot tile + main word layers
        int dotIdx = -1;
        int wordFirst = 0;
        int wordCount = 0;
    };

    struct FlareEntry {
        int page = 0;
        float ratio = 0;
        float size = 0;
    };

    bool load(Disc& disc);
    bool loadChunk(int chunkIdx, Course& outCourse) const;
    static bool readSkeleton(const uint8_t* parents, size_t parentsSize, const uint8_t* rest, size_t restSize,
                             const uint8_t* bound, size_t boundSize, Skeleton& out);
    static bool readAnim(const uint8_t* rot, size_t rotSize, const uint8_t* trans, size_t transSize, Anim& out);
    static void evalSkeleton(const Skeleton& skel, const Anim& anim, int frame,
                             const Vec3& rootPos, const Vec3& rootRot,
                             std::vector<Mat4>& outSkins);
    void buildAiSubmesh(int subIdx, const std::vector<Mat4>& skins, const Vec3& rootPosGl,
                        const FzPart* morphA, const FzPart* morphB, float morphT,
                        const FzPart* clothFz, int clothFrame,
                        const Vec3 lightDirs[3], const float lightInt[3], float ambient,
                        std::vector<Renderer::DynVertex>& outVerts) const;
    bool unpackIntertitle(int idx, Intertitle& out) const;

    bool loaded = false;
    std::vector<uint8_t> raw0896;
    std::vector<uint32_t> offs0896;
    GsMem gsCity;

    std::vector<uint8_t> raw0897;
    std::vector<uint32_t> offs0897;

    Model aiModel;
    std::vector<Page> dynPages;
    std::vector<FzPart> fzParts;  // parts 4..35 -> index 0..31
    MorphTimeline morphTimelines[8]{};

    Skeleton aiSkel;
    Anim aiAnims[19];   // 0..18 -> rot parts 39..57, trans parts 58..76
    Skeleton carSkel;
    Anim carAnims[14];  // 0..13 -> rot parts 80..93, trans parts 94..107
    CamTrack cams[32];  // parts 108..139

    Page fmPage;                          // part 147: "RIDGE CITY FM 76.5MHz" banner, drawn 1:1
    Page sparkPage;                       // part 141: 16x16 spark core
    Page flarePages[5];                   // part 140
    FlareEntry flareEntries[13]{};
    Vec3 sunPos{400.28717f, -800.323181f, -646.086426f};

    int interDurations[5]{120, 80, 80, 80, 240};
    std::vector<SpriteSpec> interTables[5];
    std::vector<uint64_t> interTex0s[5];
    std::vector<ScriptOp> script;
};

}  // namespace rrv
