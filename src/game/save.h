// What is kept between plays: the records and the player's choices. One small file, written
// whole to a new name and then put in place; if the power is cut between the two, the new
// one is read.
#pragma once
#include <cstdint>
#include <string>

namespace rrv {

struct SaveData {
    static constexpr int kClasses = 3, kCourses = 7, kSectors = 3;
    // Milliseconds; negative: none set yet, and the disc's own record stands.
    int32_t lap[kClasses][kCourses];
    int32_t sector[kClasses][kCourses][kSectors];
    int32_t total[kClasses][kCourses];
    // The player's choices.
    int32_t course = 0, car = 0, variant = 0, song = 0, camera = 0;
    bool manual = false;
    int32_t races = 0;  // run to the finish
    int32_t difficulty = 0;  // the career's, chosen at NEW ENTRY: 0 EASY, 1 NORMAL, 2 HARD (version 2 on)
    // Entered at NEW ENTRY (version 3 on): the team's name (16 letters at most) and its
    // driver's (8), empty when none was entered, and its paint, TYPE A to D as 0 to 3.
    char team[17] = {}, driver[9] = {};
    int32_t paint = 0;
    // Version 4 on. How far the team has driven, in metres (the original's 0x1e2b9c0), and
    // whether 999 km has been passed (0x1e2b9e5).
    int32_t metres = 0, passed999 = 0;
    // The original's event history (0x1e2dc44, count 0x1e2dcb8): what has happened since the
    // last STATUS REPORT, each as three numbers and the message that tells it (F_251660).
    static constexpr int kEvents = 29;
    struct Event { uint8_t a = 0, b = 0, c = 0, type = 0; };
    Event events[kEvents];
    int32_t eventCount = 0;
    void addEvent(int type, int a, int b, int c);
    void clearEvents();  // F_251a30
    SaveData();
};

class SaveFile {
public:
    explicit SaveFile(std::string path = {}) : path_(std::move(path)) {}
    bool enabled() const { return !path_.empty(); }
    bool exists() const;
    bool present() const;  // a file there, whether or not it can be read
    // False: none, or not one of these files; `out` is then left alone.
    bool load(SaveData& out) const;
    bool save(const SaveData& in) const;
    long long stamp() const;  // when it was last written; -1: not there
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

}  // namespace rrv
