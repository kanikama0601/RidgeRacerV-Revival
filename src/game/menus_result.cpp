// The screens of how a race went, each mode's as the original draws it. As in menus.cpp the
// first call lies on top.
#include <algorithm>
#include <cmath>

#include "data/bytes.h"
#include "game/ease.h"
#include "game/menus.h"
#include "game/menutext.h"

namespace rrv {
namespace {
constexpr uint32_t kResultWord = 0x332868, kRetire = 0x332870, kTime = 0x32c260, kPlace = 0x332918, kSpeed = 0x32b280, kNoTime = 0x32b290, kNoSpeed = 0x32b2a0;
// A Grand Prix's and PAC-MAN's.
constexpr uint32_t kRanks[4] = {0x332898, 0x332890, 0x332880, 0x332888}, kRoundLine = 0x32b0b0, kGpLap = 0x32b0c0, kGpNoLap = 0x32b0f0,
                   kGpTotal = 0x32b120, kGpNoTotal = 0x32b150, kQuitGp = 0x32b178, kWin = 0x332960, kLose = 0x332968, kPacLap = 0x32b598,
                   kPacNoLap = 0x32b5c8, kPacTotal = 0x32b540, kPacNoTotal = 0x32b570;
// Time Attack's.
constexpr uint32_t kReverse = 0x3328c8, kTotalLine = 0x3328d0, kLapLine = 0x32b2b0, kSectorChart = 0x32b2c0, kRecord = 0x3328d8, kYours = 0x32b2d8,
                   kSector1 = 0x32b2e8, kSectorLine = 0x32b2f8, kTotal = 0x3328e0, kCongratulations = 0x32b320, kNewRecord = 0x32b308, kLapWord = 0x3328e8,
                   kTotalWord = 0x32b338, kPlaces[4] = {0x332908, 0x332900, 0x3328f0, 0x3328f8}, kEnterName = 0x32b348, kOk = 0x3328b0, kNameWord = 0x332910,
                   kTotalRanking = 0x32b358, kLapRanking = 0x32b370, kSelectInformation = 0x32b388;
// The free run's and the 99 Trial's.
constexpr uint32_t kDistanceLine = 0x32b3e8, kLapsLine = 0x332938, kTotalTime = 0x32b438, kNoLongTime = 0x32b448, kNoTrialSpeed = 0x32b460, kLongTime = 0x32b470,
                   kTrialSpeed = 0x32b490, kFastestLap = 0x32b4a0, kLapsWord = 0x32b4b0, kTrialRanking = 0x32b4c0, kRankSpeed = 0x32b4d0, kRankLaps = 0x332940;
constexpr int kNameSprite = 47;

std::string clock(const std::string& f, int ms) { return fill(f, {double(ms / 1000 / 60), double(ms / 1000 % 60), double(ms % 1000)}); }
std::string longClock(const std::string& f, int ms) {
    const int s = ms / 1000;
    return fill(f, {double(s / 3600), double(s / 60 % 60), double(s % 60), double(ms % 1000)});
}
double kmh(float metres, int ms) { return double(metres * 3600.f / float(ms)); }
}  // namespace

// What the two rankings' new names share: the name and where it is changed, the letter large
// in its ring with an arrow above and below.
void Menus::nameLetters(const Result& r) {
    text(5, 206, 274, word(kEnterName), colour(251));
    text(7, 556, 290, word(kOk), colour(r.column == 8 ? 248 : 251));
    text(1, 278, 290, named(word(kNameWord), r.name), colour(251));
    if (r.column == 8) {
        sprite(170, 528, 288, colour(235));
    } else {
        // F_25bd40: a line lit at a point that runs along it and back.
        const uint32_t c = colour(244) & 0xffffff00u;
        const int t = r.glow % 128, u = t % 64, k = t < 64 ? u : 64 - u;
        const float x = float(r.column * 20 + 278), lit = float((64 * int(x) + 20 * k) >> 6);
        line(x, 305, lit, 305, c, c | 0x80);
        line(lit, 305, x + 20, 305, c | 0x80, c);
    }
    arrow(83, 109, 12, 0, colour(243));
    arrow(83, 268, 12, 1, colour(243));
    const size_t at = size_t(std::min(r.column, 7));
    if (at < r.name.size() && uint8_t(r.name[at]) > 32) {
        const std::string letter(1, r.name[at]);
        vectorText(letter, 83, 229, 2.8f, colour(243), 0xa3);
        vectorText(letter, 87, 233, 2.8f, colour(243), 0xa5);
    }
    ring(3, 82, 189, 1.2f, colour(243));
}

void Menus::result(const Result& r) {
    if (!ready()) return;
    const uint8_t* table = courseTable_ + 36 * (r.course % 7);
    const float metres = float(int16_t(u16(table + 22)));
    slotted(r.course);
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const uint32_t white = colour(251), blue = colour(252), c243 = colour(243);
    auto centred = [&](int font, float x, float y, const std::string& s, uint32_t c) { text(font, x - float(width(font, s) / 2), y, s, c); };
    auto rules = [&] {
        for (float y : {98.f, 136.f}) line(200, y, 600, y, c243, c243);
    };
    auto courseWord = [&] { slotSprite(kNameSprite, r.course, 208, 107, white); };
    auto place = [&](int at) { return fill(word(kPlaces[std::min(at, 3)]), {double(at + 1)}); };
    const int driven = int(r.lapMs.size()), best = driven ? *std::min_element(r.lapMs.begin(), r.lapMs.end()) : 0;
    // The word of how it ended, and its first letter in orange over it when that was well.
    auto ending = [&](const std::string& s) {
        if (!r.finished) { vectorText(word(kRetire), 368, 131, 0.8173f, c243); return; }
        const float x = float(f2i(f32(logoSteps_ + 4 * (uint8_t(s[0]) - 32)))) * 0.02f + 360;
        if (r.passed) vectorText(s.substr(0, 1), x, 131, 0.8173f, c243, 0xb0);
        vectorText(s, x, 131, 0.8173f, c243);
    };
    auto roundLine = [&] {
        const std::string f = word(kRoundLine);
        return fill(f.substr(0, f.find("%s")), {double(r.round + 1)});
    };
    hold();
    if (r.fade > 0) rect(left, 0, right - left, 448, uint32_t(r.fade));
    if (r.white > 0) rect(left, 0, right - left, 448, 0xffffff00u | uint32_t(r.white));
    raceHeading(r.subtitle);
    if (!r.items.empty()) choices(r.items, r.at, r.count);
    switch (r.page) {
    case Result::kGp:
    case Result::kPac: {
        const bool gp = r.page == Result::kGp;
        rules();
        text(5, 265, 120, word(kResultWord), white);
        ending(gp ? fill(word(kRanks[std::min(r.place, 3)]), {double(r.place + 1)}) : word(r.passed ? kWin : kLose));
        if (gp) text(3, 201, 84, roundLine() + courseName(r.course % 7), 0xe0e0e080u);
        const uint32_t c = gp ? less(c243, f2i(ease(r.dialog, 18, 127))) : c243;
        const int from = gp ? 187 - 3 * r.laps : 166;
        auto lapLine = [&](int k) {
            std::string s;
            if (k < driven) {
                const int ms = r.lapMs[size_t(k)];
                s = fill(word(gp ? kGpLap : kPacLap), {double(k + 1), double(ms / 1000 / 60), double(ms / 1000 % 60), double(ms % 1000), kmh(metres, ms)});
            } else s = fill(word(gp ? kGpNoLap : kPacNoLap), {double(k + 1)});
            text(6, 243, float(from + 15 * k), s, c);
        };
        auto totalLine = [&] {
            const std::string s = r.finished ? fill(word(gp ? kGpTotal : kPacTotal), {double(r.total / 1000 / 60), double(r.total / 1000 % 60), double(r.total % 1000), kmh(metres * float(r.laps), r.total)})
                                             : word(gp ? kGpNoTotal : kPacNoTotal);
            text(6, 246, gp ? float((r.laps + 1) * 15 - (3 * r.laps - 181)) : 226.f, s, c);
        };
        if (!gp) totalLine();
        for (int k = 0; k < (gp ? r.laps : 3); ++k) lapLine(k);
        if (gp) {
            totalLine();
            if (r.dialog > 0) text(8, 339, 200, word(kQuitGp), less(c243, f2i(127.f - ease(r.dialog, 18, 127))));
        }
        break;
    }
    case Result::kTimes:
    case Result::kNewTimes:
    case Result::kTimeRanks: {
        rules();
        courseWord();
        if (r.reverse) text(5, 547, 139, word(kReverse), colour(250));
        text(5, 221, 152, word(kResultWord), white);
        const std::string none = word(kNoTime), slow = word(kNoSpeed);
        auto time = [&](int ms) { return clock(word(kTime), ms); };
        auto speed = [&](float m, int ms) { return fill(word(kSpeed), {kmh(m, ms)}); };
        if (r.page == Result::kTimes && !r.sectors) {
            text(6, 240, 236, word(kTotalLine), white);
            text(6, 325, 236, r.finished ? time(r.total) : none, white);
            text(6, 428, 236, r.finished ? speed(metres * 3, r.total) : slow, white);
            for (int k = 0; k < 3; ++k) {
                const float y = float(176 + 15 * k);
                text(6, 246, y, fill(word(kLapLine), {double(k + 1)}), white);
                text(6, 325, y, k < driven ? time(r.lapMs[size_t(k)]) : none, white);
                text(6, 428, y, k < driven ? speed(metres, r.lapMs[size_t(k)]) : slow, white);
            }
        } else if (r.page == Result::kTimes) {
            text(7, 216, 166, word(kSectorChart), colour(248));
            text(6, 330, 188, word(kRecord), white);
            text(6, 450, 188, word(kYours), blue);
            for (int k = 0; k < 3; ++k) {
                const float y = float(204 + 15 * k);
                text(6, 226, y, k ? fill(word(kSectorLine), {double(k + 1)}) : word(kSector1), white);
                text(6, 330, y, time(r.bestSplit[k]), white);
                text(6, 476, y, r.finished ? time(r.split[k]) : none, blue);
            }
            text(6, 233, 266, word(kTotal), white);
            text(6, 330, 266, time(r.bestLap), white);
            text(6, 476, 266, r.finished ? time(best) : none, blue);
        } else if (r.page == Result::kNewTimes) {
            text(8, 267, 168, word(kCongratulations), blue);
            text(5, 294, 194, word(kNewRecord), white);
            text(8, 278, 214, word(kLapWord), white);
            text(8, 357, 214, time(best), white);
            if (r.lapPlace >= 0) text(8, 508, 214, place(r.lapPlace), colour(250));
            text(8, 242, 232, word(kTotalWord), white);
            text(8, 357, 232, time(r.total), white);
            if (r.totalPlace >= 0) text(8, 508, 232, place(r.totalPlace), colour(250));
            nameLetters(r);
        } else {
            const SaveData::Rank* ranks = r.lapRanks ? r.bests : r.totals;
            text(7, 196, 166, word(r.lapRanks ? kLapRanking : kTotalRanking), colour(248));
            for (int k = 0; ranks && k < SaveData::kTop; ++k) {
                const float y = float(190 + 16 * k);
                const uint32_t c = k == (r.lapRanks ? r.lapPlace : r.totalPlace) ? blue : white;
                text(6, 209, y, fill(word(kPlace), {double(k + 1)}), c);
                centred(6, 303, y, ranks[k].name, c);
                text(6, 377, y, time(ranks[k].ms), c);
                text(6, 475, y, speed(r.lapRanks ? metres : metres * 3, ranks[k].ms), c);
            }
            text(5, 330, 293, word(kSelectInformation), white);
            for (int k = 0; k < 2; ++k) {
                const uint32_t c = colour(235);
                sprite(166, float(262 + 261 * k), 288, c, 12);
                sprite(168, float(274 + 261 * k), 288, c);
                line(275, float(288 + 19 * k), 536, float(288 + 19 * k), c243, c243);
                sprite(71 + k, float(266 + 261 * k), 292, white);
            }
        }
        break;
    }
    case Result::kDistance:
        centred(7, 400, 200, fill(word(kDistanceLine), {double(r.metres / 1000), double(r.metres % 1000)}), white);
        break;
    case Result::kLaps:
    case Result::kNewLaps:
    case Result::kLapRanks:
        rules();
        courseWord();
        if (r.page == Result::kLaps) {
            text(6, 257, 164, word(kResultWord), white);
            text(8, 350, 190, fill(word(kLapsLine), {double(driven)}), white);
            text(6, 262, 232, word(kTotalTime), white);
            text(6, 300, 247, r.total ? longClock(word(kLongTime), r.total) : word(kNoLongTime), white);
            text(6, 443, 247, r.total ? fill(word(kTrialSpeed), {kmh(float(r.metres), r.total)}) : word(kNoTrialSpeed), white);
            text(6, 262, 265, word(kFastestLap), white);
            // F_27f6a8 gives 599999 for no lap at all.
            text(6, 300, 280, clock(word(kTime), driven ? best : 599999), white);
        } else if (r.page == Result::kNewLaps) {
            text(8, 267, 160, word(kCongratulations), blue);
            text(5, 294, 186, word(kNewRecord), white);
            text(8, 314, 206, fill(word(kLapsWord), {double(driven)}), white);
            if (r.totalPlace >= 0) text(8, 436, 206, place(r.totalPlace), colour(250));
            nameLetters(r);
        } else {
            text(5, 194, 150, word(kTrialRanking), colour(248));
            for (int k = 0; r.trials && k < SaveData::kTop; ++k) {
                const SaveData::TrialRank& t = r.trials[k];
                const float y = float(177 + 16 * k);
                text(6, 182, y, fill(word(kPlace), {double(k + 1)}), white);
                centred(6, 280, y, t.name, white);
                text(6, 360, y, fill(word(kRankLaps), {double(t.laps)}), white);
                text(6, 422, y, longClock(word(kLongTime), t.ms), white);
                text(6, 543, y, fill(word(kRankSpeed), {double(t.ms ? int(int64_t(t.metres) * 3600 / t.ms) : 0)}), white);
            }
        }
        break;
    case Result::kLost: {
        const MenuArt::Sprite& s = art_.sprite(MenuArt::kSecond + 267);
        newCall();
        quad(float(282 + s.x + 1), float(190 + s.y + 1), float(s.w), float(s.h), float(s.u), float(s.v), float(s.w), float(s.h), white);
        break;
    }
    }
    recordBackground(r.course, r.frame, 0);
    release();
    panel();
    guide(r.page == Result::kNewTimes || r.page == Result::kNewLaps ? 16 : r.items.size() > 1 ? 8 : 11);
    raceInfo(r.info);
}

}  // namespace rrv
