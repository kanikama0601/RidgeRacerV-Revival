// The course's electric boards: the words on the gantries, the signals along the road and the
// big screen with the song. Drawn by the original beside the course (F_221598, F_2217b8).
#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"

namespace rrv {

class Disc;
class GsMem;

struct Boards {
    // As they are on the disc: the course's file of them, and the executable's list of places.
    struct Source {
        struct Place { int kind; float angle; Vec3 at; };
        std::vector<uint8_t> file;
        std::vector<Place> places;
    };
    static bool read(Disc& disc, int course, int time, Source& out);

    // What they show in a frame.
    struct Show {
        int start = -1, finish = -1;     // the words (a model's number) on the two gantries
        int song = -1;                   // on the big screen, 0 to 13; -1: the radio's sign
        int frame = 0;                   // of Pac-Man beside the song
        uint8_t lights[3] = {128, 16, 0};  // the three kinds of signal, 0x80 is full
        bool reverse = false;            // the course is driven backwards
    };

    // Takes the pictures: the words' from the course's textures in `gs`, then the big screen's,
    // which are sent there over the course's own.
    bool load(const Source& src, GsMem& gs);
    // Which of the big screen's two parts a strip of the course with this TEX0 is, or -1. Its
    // strips are given to addPanel() (u, v in texels) and drawn from here.
    int panel(uint64_t tex0) const;
    void addPanel(int panel, const std::vector<Vertex>& strip);

    // The triangles to draw, seen from `eye`: solid ones, then those blended over the picture.
    void build(const Show& show, Vec3 eye, std::vector<Vertex>& solid, std::vector<Vertex>& blended) const;

    Page page;  // all their pictures

private:
    // The words and signals of the file, by number, which the places' kinds choose from.
    enum Kind { kSignals = 7, kStart = 7, kFinish = 12, kStartReverse = 20, kFinishReverse = 21 };
    static constexpr int kPacMan = 8, kScreen = kPacMan + 1, kPictures = kScreen + 15;  // none, 8 frames; the sign, 14 songs
    struct Spot { int x = 0, y = 0; };
    struct Panel { uint32_t bp = 0, cbp = 0; int x = 0, y = 0; std::vector<Vertex> triangles; };
    std::vector<Source::Place> places_;
    std::vector<std::vector<Vertex>> models_;  // triangles
    Spot pictures_[kPictures];
    Panel panels_[2];  // Pac-Man, the song
    int panelCount_ = 0;
};

}  // namespace rrv
