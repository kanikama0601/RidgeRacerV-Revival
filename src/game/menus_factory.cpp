// The factory's DESIGN, GARAGE and RECORD, and the screens of what is won after a race, drawn
// as the original draws them. As in menus.cpp the first call lies on top.
#include <algorithm>
#include <cmath>

#include "data/bytes.h"
#include "game/ease.h"
#include "game/menus.h"
#include "game/menutext.h"

namespace rrv {
namespace {
constexpr uint32_t kGrey = 0x80808080u;
// GARAGE's and DESIGN's titles, choices and notes.
constexpr uint32_t kSelectGarage = 0x32c670, kGarageItems = 0x30add0, kGarageNotes = 0x32c5d0, kSelectDesign = 0x32d698, kDesignItems = 0x32d5d0,
                   kDesignNotes = 0x32d610, kViews[4] = {0x32c680, 0x32c6c8, 0x32c6a8, 0x32c6b8};
constexpr int kGarageMessages = 11, kDesignMessages = 12, kRecordMessages = 14;
// RECORD's.
constexpr uint32_t kRecordPageNames = 0x32d0f0, kReport = 0x332ac0 /* the first's, in the list */, kSelectRecord = 0x32d190, kPageLine = 0x32d5b0, kSelectInformation = 0x32d308, kTime = 0x32c260,
                   kNoTime = 0x32d370, kNoDuelTime = 0x32d3d0, kPlain = 0x332ae0, kDifficulties = 0x32d1c0;
constexpr uint32_t kRacesLine = 0x32d320, kKinds = 0x32d270, kDuelClasses = 0x32d2b8, kGpClasses = 0x32d2e0, kClassLine = 0x32d330, kGpLine = 0x332af0,
                   kRoundLine = 0x32d340, kReverse = 0x332af8, kResult = 0x32d350, kRetire = 0x332b00, kRank = 0x332b08, kNoRank = 0x332b30,
                   kTotalTime = 0x32d360, kCarWord = 0x332b10, kFastestLap = 0x32d3e0, kRivals = 0x32d380, kVersus = 0x332b18, kWin = 0x332b20,
                   kLose = 0x332b28, kPacWin = 0x332b48, kPacLose = 0x332b50, kFarLine = 0x32d3f0, kDistanceLine = 0x32d410, kTrialWord = 0x32d428,
                   kLapWord = 0x332b38, kPacWord = 0x332b40, kDuelCourses = 0x304330, kCarNames = 0x303990;
constexpr uint32_t kStandardLine = 0x32d438, kExtraLine = 0x332b68, kMaximumLine = 0x32d448, kWinsLine = 0x332b58, kPerfect = 0x332b60, kWins = 0x32d458,
                   kTotalRecord = 0x32d468, kLapRecord = 0x32d478, kCourseLine = 0x332b70, kTotalRanking = 0x32d4a8, kLapRanking = 0x32d4d0,
                   kPlaceLine = 0x332b78, kSpeedLine = 0x32d4c0, kTrialRanking = 0x32d4e8, kLapsLine = 0x32d4f8, kLongTime = 0x32d508,
                   kTrialSpeed = 0x32d528, kReturnTo = 0x32d538, kFactoryMenu = 0x32d548;
// DESIGN's.
constexpr uint32_t kPaintWord = 0x332b98, kPatternWord = 0x332ba0, kUserSetWord = 0x32d710, kPatternNames = 0x32d6e8,
                   kSwatches = 0x30ae70, kColourLine = 0x32d6b8, kEditAsk = 0x332b88, kSliderNames = 0x32d6c8, kPercent = 0x332b90;
constexpr uint32_t kPanelTitles[6] = {0x32d898, 0x32d8a8, 0x32d8b8, 0x32d8c8, 0x32d8d8, 0x32d8e8};
constexpr uint32_t kMainItems = 0x32d720, kPatternItems = 0x32d7a8, kSampleItems = 0x32d7d8, kSetItems = 0x32d818, kWheelItems = 0x32d848, kEditItems = 0x32d878;
constexpr uint32_t kSelectNumber = 0x32ed20, kNumberOk = 0x333260, kNumberNo = 0x333268;
// After a race.
constexpr uint32_t kSaveGame = 0x32afc0, kSaveYes = 0x332840, kSaveNo = 0x332848;
constexpr int kPlanSprite = 34;

// The presentation's.
constexpr uint32_t kGrades = 0x32c838, kMakers = 0x32c868, kGradeLine = 0x32c8a8, kDrift = 0x32c8b8, kGrip = 0x32c8c8, kLength = 0x32c8d8,
                   kColon = 0x332a28, kMillimetres = 0x332a30, kWidth = 0x32c8e8, kHeight = 0x32c8f8, kNewCar = 0x32c908, kReady = 0x32c920,
                   kEngineGrades = 0x32c930, kDrives = 0x32c960, kGearboxes = 0x32c990, kDisplacement = 0x32c9c0, kTransmission = 0x32c9d0,
                   kOperate = 0x32c9e0, kNewEngine = 0x32c9f0, kFireUp = 0x32ca08, kCc = 0x332a38, kBodyRows = 0x303990, kEngineRows = 0x303b88;

int away(int count) { return f2i(127.f - ease(count, 18, 127)); }  // what is still to come in
}  // namespace

void Menus::both(int font, float x, float y, const std::string& s, uint32_t face, uint32_t shade) {
    text(font, x, y, s, face);
    text(font, x + 2, y + 2, s, shade);
}

void Menus::lines(int c, int from, int to) {
    for (int y = from; y < to; y += 4) line(screenLeft(), float(y), screenRight(), float(y), colour(c), colour(c));
}

void Menus::panel() {
    const MenuArt::Sprite& p = art_.sprite(27);
    across(Renderer::kMenu, float(p.x - 1), float(p.y - 1), float(p.w), float(p.h), float(p.u), float(p.v), MenuArt::kW, MenuArt::kH, kGrey);
}

// F_27bd38: the dot before the choice, two lines that run in from the left and a wedge from
// the right that stops short of its words, each with its shadow.
void Menus::band(int y, int w, int count) {
    const float left = screenLeft(), right = screenRight();
    sprite(95, 62, float(y), colour(251));
    const float to = left + float(f2i(ease(count, 18, right - left)));
    const uint32_t rule = less(colour(243), away(count)), under = less(colour(246), away(count));
    line(left, float(y - 4), to, float(y - 4), rule, rule);
    line(left, float(y + 16), to, float(y + 16), rule, rule);
    sprite(95, 64, float(y + 2), colour(246));
    line(left, float(y - 2), to, float(y - 2), under, under);
    line(left, float(y + 18), to, float(y + 18), under, under);
    for (int s = 0; s < 2; ++s) {
        // F_258330 lowers the colour, not its alpha: the wedges come out of the dark.
        const uint32_t c = colour(s ? 246 : 251);
        const int by = away(count);
        auto part = [&](int k) { const int v = int(c >> k & 255); return uint32_t(v < by ? 0 : v - by) << k; };
        const uint32_t col = part(24) | part(16) | part(8) | (c & 255);
        const float x = 640 - float(f2i(ease(count, 18, float(544 - w)))) + float(2 * s), top = float(y + 2 * s);
        newCall();
        const float p[10] = {x, top + 6, x + 16, top, x + 16, top + 13, right, top, right, top + 13};
        const uint32_t cs[3] = {col, col, col};
        triangle(p, cs);
        triangle(p + 2, cs);
        triangle(p + 4, cs);
    }
}

void Menus::factoryList(const FactoryList& f) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const bool design = f.which == 1;
    const int n = design ? 4 : 5, block = design ? 3 : 4;
    tiles_ = f.frame;
    hold();
    if (f.fade > 0) rect(left, 0, right - left, 448, uint32_t(f.fade));
    text(0, left + 10, 70, word(design ? kSelectDesign : kSelectGarage), colour(251));
    auto name = [&](int k) { return word(design ? kDesignItems + uint32_t(16 * k) : kGarageItems + uint32_t(8 * k)); };
    auto row = [&](int k) { return 28 * k + 18 * (k / block) + 121; };
    for (int k = 0; k < n; ++k)
        if (!design || f.number || k != 2) both(7, 88, float(row(k)), name(k), colour(251), colour(246));
    const int w = width(7, name(f.at)), y = row(f.at);
    say(5, float(w + 116), float(y + 1), word(design ? kDesignNotes + uint32_t(28 * f.at) : kGarageNotes + uint32_t(32 * f.at)), 246,
        f2i(127.f - ease(f.count - 18, 24, 127)));
    band(y, w, f.count);
    gpBackground(-1, 0);
    release();
    panel();
    guide(2);
    info(f.info, design ? kDesignMessages : kGarageMessages);
}

void Menus::garageView(Show show, bool one, int fade, int message) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    hold();
    if (fade > 0) rect(left, 0, right - left, 448, uint32_t(fade));
    text(7, left + 24, 82, word(kViews[show]), colour(251));
    release();
    panel();
    guide(one ? 14 : 13);
    info(message, kGarageMessages);
}

// F_277390 with a course's plan, or none.
void Menus::recordBackground(int course, int frame, int count) {
    const float left = screenLeft(), right = screenRight();
    (void)count;
    vignette(246, 168, 419, 206);
    lines(128);
    if (course >= 0) slotSprite(kPlanSprite + course % 7, course % 7, 224, 70, 0x80808000u | 51u);
    rect(left, 0, right - left, 448, colour(129));
    tiles(frame);
}

// "select information" between its two arrows and lines.
void Menus::moreSheets(uint32_t c251, uint32_t c243) {
    for (int i = 0; i < 2; ++i) {
        sprite(58 + i, float(268 + 261 * i), 294, c251);
        sprite(57, float(262 + 261 * i), 288, c251);
        line(275, float(288 + 22 * i), 536, float(288 + 22 * i), c243, c243);
    }
    text(5, 330, 294, word(kSelectInformation), c251);
}

void Menus::record(const Record& r, const SaveData& s, const std::string& team) {
    if (!ready() || r.pages.empty()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const int n = int(r.pages.size()), page = r.pages[size_t(r.at)].page, sheets = r.pages[size_t(r.at)].sheets;
    const int count = std::min(r.count, r.sheetCount);
    const int difficulty = std::clamp(int(s.difficulty), 0, 2);
    const SaveData::Past* past = page == 1 && r.sheet < SaveData::kHistory ? &s.past[r.sheet] : nullptr;
    auto duelCourse = [&](int k) { const uint8_t* p = words_->table(kDuelCourses + uint32_t(8 * k)); return p ? int(u32(p)) % 7 : 0; };
    // The course whose plan lies behind.
    // The duels' page has a sheet for each one open (0x1e2b9f8 at 2 or more).
    int duelAt = 0;
    for (int k = 0, n = 0; k < SaveData::kDuels; ++k)
        if (s.duelState[k] >= 2 && n++ == r.sheet) duelAt = k;
    int course = -1;
    if (past)
        switch (past->kind) {
        case 1: course = duelCourse(std::min<int>(past->sub, 4)); break;
        case 4: course = 0; break;
        case 5: course = 2; break;
        default: course = past->course % 7; break;
        }
    else if (page == 3) course = duelCourse(duelAt);
    else if (page >= 4 && page <= 6) course = r.sheet % 7;
    else if (page == 7) course = 0;
    else if (page == 8) course = 2;
    if (course >= 0) slotted(course);

    hold();
    if (r.fade > 0) rect(left, 0, right - left, 448, uint32_t(r.fade));
    const uint32_t white = less(colour(251), away(count)), dark = less(colour(246), away(count)), orange = less(colour(248), away(count)),
                   red = less(colour(250), away(count));
    auto put2 = [&](int font, float x, float y, const std::string& t) { both(font, x, y, t, white, dark); };
    auto mid = [&](int font, int x, float y, const std::string& t, uint32_t c) { both(font, float(x - width(font, t) / 2), y, t, c, dark); };
    auto time = [&](int ms) { return fill(word(kTime), {double(ms / 1000 / 60), double(ms / 1000 % 60), double(ms % 1000)}); };
    auto number = [&](uint32_t format, double v) { return fill(word(format), {v}); };
    auto duelName = [&](int k) { const std::string t = word(kRivals + uint32_t(16 * k)); return k == 4 ? t : named(word(kVersus), t); };
    if (sheets >= 2) {
        const std::string t = fill(word(kPageLine), {double(r.sheet + 1), double(sheets)});
        both(5, float(600 - width(5, t)), 138, t, less(colour(251), away(r.count)), colour(246));
    }
    switch (page) {
    case 0: {  // F_286c50
        int first = 0, trophies = 0, medals = 0;
        for (const auto& c : s.taFirst) for (int v : c) first += v == 1;
        for (int v : s.trophy) trophies += v > 0;
        for (int v : s.medal) medals += v > 0;
        const struct { uint32_t label; float x; std::string value; } rows[9] = {
            {0x32d1d8, 264, team},
            {0x32d1e8, 251, number(0x332ad0, s.design.number)},
            {0x32d1f8, 271, word(kDifficulties + uint32_t(8 * difficulty))},
            {0x32d208, 283, number(0x332ad8, s.metres / 1000)},
            {0x32d218, 269, number(kPlain, first)},
            {0x332ae8, 321, number(kPlain, r.cars)},
            {0x32d228, 291, number(kPlain, r.engines)},
            {0x32d238, 280, number(kPlain, trophies)},
            {0x32d248, 297, number(kPlain, medals)}};
        for (int i = 0; i < 9; ++i) {
            put2(6, rows[i].x, float(149 + 18 * i), word(rows[i].label));
            put2(6, 386, float(149 + 18 * i), rows[i].value);
        }
        break;
    }
    case 1: {  // F_287398, then the race's own kind
        if (!past) break;
        moreSheets(less(colour(251), away(r.count)), less(colour(243), away(r.count)));
        const std::string head = named(number(kRacesLine, s.raced - r.sheet), word(kKinds + uint32_t(12 * std::min<int>(past->kind, 5))));
        put2(6, 210, 156, head);
        const float after = float(width(6, head) + 218);
        const std::string name = courseName(past->course % 7);
        const bool backwards = past->course >= 7;
        auto pair = [&](uint32_t label, float x, float at, float y, const std::string& value) { put2(6, x, y, word(label)); put2(6, at, y, value); };
        if (past->kind == 0) {  // F_2879f8
            put2(5, after, 158, named(word(kClassLine), word(kGpClasses + uint32_t(12 * (past->sub == 15 ? 2 : past->sub % 5 ? 1 : 0)))));
            const std::string gp = named(word(kGpLine), gpName(past->sub, 0));
            both(8, 242, 182, gp, orange, dark);
            put2(5, float(width(8, gp) + 246), 188, named(number(kRoundLine, past->best + 1), name));
            if (backwards) both(5, 502, 198, word(kReverse), red, dark);
            const bool out = past->result == 14;
            pair(kResult, 320, 405, 215, out ? word(kRetire) : number(kRank, past->result + 1));
            pair(kTotalTime, 286, 405, 230, out ? word(kNoTime) : time(past->ms));
            pair(kCarWord, 356, 405, 245, word(kCarNames + uint32_t(24 * past->car)));
        } else if (past->kind == 1) {  // F_287e38
            const int k = std::min<int>(past->sub, 4);
            mid(8, 400, 179, duelName(k), orange);
            mid(5, 404, 204, courseName(course), white);
            pair(kResult, 320, 406, 226, word(past->result ? kLose : kWin));
            pair(kTotalTime, 286, 406, 241, past->result == 2 ? word(kNoDuelTime) : time(past->ms));
            pair(kFastestLap, 270, 406, 256, past->result == 2 ? word(kNoDuelTime) : time(past->best));
        } else if (past->kind == 2) {  // F_288338
            put2(5, after, 158, named(word(kClassLine), word(kDuelClasses + uint32_t(12 * std::min<int>(past->sub, 2)))));
            mid(8, 404, 181, name, orange);
            if (backwards) mid(5, 404, 200, word(kReverse), red);
            pair(kTotalTime, 289, 409, 222, past->best <= 0 ? word(kNoTime) : time(past->ms));
            pair(kFastestLap, 273, 409, 237, past->best <= 0 ? word(kNoTime) : time(past->best));
            pair(kResult, 323, 409, 252, past->result >= 5 ? word(kNoRank) : number(kRank, past->result + 1));
        } else if (past->kind == 3) {  // F_288728
            mid(8, 404, 193, name, orange);
            if (backwards) mid(5, 404, 212, word(kReverse), red);
            const int m = past->best;
            mid(6, 404, 236, m > 999999 ? fill(word(kFarLine), {double(m / 1000000), double(m / 1000 % 1000), double(m % 1000)})
                                        : fill(word(kDistanceLine), {double(m / 1000), double(m % 1000)}), white);
        } else if (past->kind == 4) {  // F_2889f0
            mid(8, 400, 186, word(kTrialWord), orange);
            pair(kLapWord, 358, 409, 222, number(kPlain, past->best));
            pair(kFastestLap, 271, 409, 237, time(past->ms));
            pair(kResult, 321, 409, 252, past->result >= 5 ? word(kNoRank) : number(kRank, past->result + 1));
        } else {  // F_288c88
            mid(8, 400, 181, word(kPacWord), orange);
            mid(5, 404, 200, courseName(2), white);
            pair(kTotalTime, 290, 409, 222, time(past->ms));
            pair(kFastestLap, 274, 409, 237, time(past->best));
            pair(kResult, 324, 409, 252, word(past->result ? kPacLose : kPacWin));
        }
        break;
    }
    case 2: {  // F_288f68
        auto gp = [&](int k, float y) {
            put2(6, 290, y, named(word(kGpLine), k == 5 ? gpName(5, 2) : gpName(k, difficulty)));
            put2(6, 440, y, number(kWinsLine, s.gpWins[k]));
            if (s.gpPerfect[k] == 1) put2(6, 500, y, word(kPerfect));
        };
        put2(5, 256, 149, word(kStandardLine));
        gp(0, 167);
        put2(5, 256, 185, word(kExtraLine));
        for (int k = 0; k < 4; ++k) gp(k + 1, float(149 + 18 * (k + 3)));
        if (difficulty == 2) { put2(5, 256, 275, word(kMaximumLine)); gp(5, 293); }
        break;
    }
    case 3: {  // F_2894c0
        const int k = duelAt;
        mid(8, 400, 160, duelName(k), orange);
        put2(7, 350, 186, number(kWins, s.duelWins[k]));
        put2(6, 284, 218, word(kTotalRecord));
        put2(6, 431, 218, time(s.duelTotal[k]));
        put2(6, 307, 232, word(kLapRecord));
        put2(6, 431, 232, time(s.duelLap[k]));
        mid(5, 404, 258, named(word(kCourseLine), courseName(course)), white);
        moreSheets(less(colour(251), away(r.count)), less(colour(243), away(r.count)));
        break;
    }
    case 4: case 5: case 6: {  // F_289b98
        const int cls = page - 4, k = r.sheet % 7, rows = std::min(count, r.lapCount);
        const uint32_t w = less(colour(251), away(rows)), d = less(colour(246), away(rows));
        const int length = int(int16_t(u16(courseTable_ + 36 * k + 22)));
        mid(8, 400, 155, courseName(k), orange);
        both(5, 204, 181, word(r.laps ? kLapRanking : kTotalRanking), w, d);
        if (!r.laps && s.rivalLeads(cls, k)) sprite(70, 610, 201, less(colour(250), away(rows)));
        const float in = r.laps ? 10.f : 0.f;
        for (int i = 0; i < SaveData::kTop; ++i) {
            const SaveData::Rank& v = r.laps ? s.lapRank[cls][k][i] : s.totalRank[cls][k][i];
            const float y = float(201 + 16 * i);
            both(6, 215 + in, y, number(kPlaceLine, i + 1), w, d);
            both(6, float(313 - width(6, v.name) / 2), y, v.name, w, d);
            both(6, 380 + in, y, time(v.ms), w, d);
            both(6, r.laps ? 478.f : 473.f, y, number(kSpeedLine, v.ms > 0 ? double(float(length) * (r.laps ? 3600.f : 10800.f) / float(v.ms)) : 0), w, d);
        }
        const std::string c = named(word(kClassLine), word(kDuelClasses + uint32_t(12 * cls)));
        both(5, float(400 - width(5, c) / 2), 140, c, less(colour(251), away(r.count)), colour(246));
        moreSheets(less(colour(251), away(r.count)), less(colour(243), away(r.count)));
        break;
    }
    case 7:  // F_28a5e0
        both(5, 204, 157, word(kTrialRanking), orange, dark);
        for (int i = 0; i < SaveData::kTop; ++i) {
            const SaveData::TrialRank& v = s.trialRank[i];
            const float y = float(177 + 16 * i);
            const int sec = v.ms / 1000;
            put2(6, 182, y, number(kPlaceLine, i + 1));
            put2(6, float(280 - width(6, v.name) / 2), y, v.name);
            put2(6, 360, y, number(kLapsLine, v.laps));
            put2(6, 422, y, fill(word(kLongTime), {double(sec / 3600), double(sec / 60 % 60), double(sec % 60), double(v.ms % 1000)}));
            put2(6, 543, y, number(kTrialSpeed, v.ms > 0 ? int(int64_t(v.metres) * 3600 / v.ms) : 0));
        }
        break;
    case 8:  // F_28a948
        put2(8, 330, 170, number(kWins, s.pacWins));
        put2(6, 284, 221, word(kTotalRecord));
        put2(6, 431, 221, time(s.pacTotal));
        put2(6, 307, 235, word(kLapRecord));
        put2(6, 431, 235, time(s.pacLap));
        mid(5, 404, 268, named(word(kCourseLine), courseName(2)), white);
        break;
    default:  // F_28ab90
        put2(7, 340, 200, word(kReturnTo));
        put2(7, 290, 220, word(kFactoryMenu));
        break;
    }
    // F_285c08: the page's name between its lines, its first letter orange, then the list.
    line(200, 98, 600, 98, colour(243), colour(243));
    line(200, 136, 600, 136, colour(243), colour(243));
    {
        const std::string name = word(kRecordPageNames + uint32_t(16 * page));
        const float x = 406 - vectorWidth(name, 0.6336f) / 2;
        const int by = away(r.count);
        if (!name.empty()) { newCall(); strips(logoFont_, int(uint8_t(name[0])) - 33, x, 127, 0.6336f, less(colour(240), by), 0xb0); }
        vectorText(name, x, 127, 0.6336f, less(colour(243), by), 0xb3);
        vectorText(name, x + 4, 129, 0.6336f, less(colour(246), by), 0xb6);
    }
    text(0, left + 10, 70, word(kSelectRecord), colour(251));
    listBand(left);
    for (int row = 0; row < 7; ++row) {
        const int p = r.pages[size_t((row + r.at + 2 * n - 2) % n)].page;
        listRow(row, word(p ? kRecordPageNames + uint32_t(16 * p) : kReport), r.at, r.was, n, r.count, left, false);
    }
    recordBackground(course, r.frame, count);
    release();
    panel();
    guide(page == 9 ? 2 : 15);
    info(page + 3, kRecordMessages);
}

// F_28b948: the set's four colours one under another; as one is opened the rest go, it rises
// to the top and "EDIT?" comes in beside it.
void Menus::colourList(const Design& d) {
    const uint8_t (*c)[3] = d.design.colours[std::clamp(int(d.design.set), 0, 2)];
    const int gone = f2i(ease(d.open, 18, 127)), rise = f2i(ease(d.open, 18, float(-24 * d.colour)));
    for (int k = 0; k < 4; ++k) {
        const bool this1 = k == d.colour;
        const int y = 24 * k + (this1 ? rise : 0), by = this1 ? 0 : gone;
        both(6, 50, float(y + 146), fill(word(kColourLine), {double(k + 1)}), less(colour(this1 ? 248 : 251), by), less(colour(246), by));
        sprite(90, 138, float(y + 144), less(colour(251), by));
        const int a = f2i(128.f - ease(this1 ? 0 : d.open, 18, 128));
        sprite(95, 138, float(y + 144), uint32_t(c[k][0] >> 1) << 24 | uint32_t(c[k][1] >> 1) << 16 | uint32_t(c[k][2] >> 1) << 8 | uint32_t(a));
    }
    const float y = float(24 * d.colour + rise);
    sprite(92, 36, y + 148, colour(251));
    both(5, 158, y + 147, word(kEditAsk), less(colour(251), gone), less(colour(246), gone));
}

void Menus::design(const Design& d) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const int set = std::clamp(int(d.design.set), 0, 2);
    // F_24c818 with a chip's sprite, in one of the car's colours.
    auto chip = [&](float x, float y, const uint8_t* c) {
        const uint32_t col = uint32_t(c[0] >> 1) << 24 | uint32_t(c[1] >> 1) << 16 | uint32_t(c[2] >> 1) << 8 | 0x80u;
        sprite(85, x + 1, y + 3, col, 14);
        sprite(89, x + 15, y + 3, col);
    };
    auto fillRect = [&](float x, float y, float w, float h, const uint8_t* c, int alpha) {
        rect(x, y, w, h, uint32_t(c[0]) << 24 | uint32_t(c[1]) << 16 | uint32_t(c[2]) << 8 | uint32_t(std::clamp(alpha, 0, 128)));
    };
    // The frame round the slider or the swatch chosen, its sides two wide.
    auto frame = [&](float x0, float x1, float y0, uint32_t c) {
        line(x0, y0, x1, y0, c, c);
        line(x1, y0, x1, y0 + 26, c, c);
        line(x0, y0 + 26, x1, y0 + 26, c, c);
        line(x0, y0, x0, y0 + 26, c, c);
        line(x1 + 1, y0, x1 + 1, y0 + 26, c, c);
        line(x0 + 1, y0, x0 + 1, y0 + 26, c, c);
    };
    hold();
    if (d.fade > 0) rect(left, 0, right - left, 448, uint32_t(d.fade));
    if (d.loading >= 0) {
        std::string s = word(0x32d938);
        const std::string marks = word(0x332bc0);
        const size_t at = s.find("%c");
        if (at != std::string::npos) s.replace(at, 2, marks.size() == 4 ? marks.substr(size_t(d.loading / 4 % 4), 1) : "");
        text(0, 428, 317, s, colour(251));
    }
    // What the panel's step draws besides (F_28d950).
    if (d.panel == Design::kUserSet) {  // F_28b7f0
        for (int k = 0; k < 3; ++k)
            for (int i = 0; i < 4; ++i) {
                sprite(91, float(94 + 27 * i), float(46 * k + 134), colour(251));
                chip(float(94 + 27 * i), float(46 * k + 134), d.design.colours[k][i]);
            }
    } else if (d.panel == Design::kColour) {
        const uint8_t* c = d.design.colours[set][d.colour];
        const int in = f2i(ease(d.open, 18, 128));
        const uint32_t rule = less(colour(243), f2i(127.f - ease(d.open, 18, 127))), under = less(colour(246), f2i(127.f - ease(d.open, 18, 127)));
        if (d.step == 3) {  // F_28bd18
            const float at = float(30 * d.slider + 138);
            frame(168, 196, at, rule);
            text(5, 206, at + 4, word(kSliderNames + uint32_t(8 * d.slider)), colour(d.slider + 167));
            arrow(216, at + 23, 6, 2, rule);
            arrow(275, at + 23, 6, 3, rule);
            auto part = [](int v) { return (v - 20) * 100 / 180; };
            for (int k = 0; k < 4; ++k) {
                uint8_t one[3] = {};
                int value;
                if (k < 3) { one[k] = c[k]; value = part(c[k]); }
                else {
                    one[0] = one[1] = one[2] = uint8_t((c[0] + c[1] + c[2]) / 3);
                    value = (part(c[0]) + part(c[1]) + part(c[2])) / 3;
                }
                fillRect(171, float(30 * k + 142), 23, 21, one, in);
                rect(175, float(30 * k + 147), 23, 21, under);
                const std::string t = fill(word(kPercent), {double(value)});
                text(6, float(270 - width(6, t)), float(30 * k + 157), t, colour(k == d.slider ? 248 : 251));
            }
            // F_259ef8: the colour itself, round.
            newCall();
            const uint32_t col = uint32_t(c[0]) << 24 | uint32_t(c[1]) << 16 | uint32_t(c[2]) << 8 | uint32_t(in);
            for (int k = 0; k < 12; ++k) {
                auto on = [&](int i, float* p) {
                    const float a = float(i % 12) * 0.0174532924f * 30;
                    p[0] = 98.f + float(int(46 * std::cos(a)));
                    p[1] = 210.f + float(int(44 * std::sin(a)));
                };
                float p[6] = {98, 210};
                on(k, p + 2);
                on(k + 1, p + 4);
                const uint32_t cs[3] = {col, col, col};
                triangle(p, cs);
            }
        } else if (d.step == 4) {  // F_28c3d0
            frame(float(32 * d.column + 158), float(32 * d.column + 186), float(30 * d.row + 138), rule);
            for (int a = 0; a < 4; ++a)
                for (int b = 0; b < 4; ++b) {
                    const uint8_t* p = words_->table(kSwatches + uint32_t((a * 4 + b) * 12));
                    if (!p) continue;
                    const uint8_t v[3] = {p[0], p[4], p[8]};
                    fillRect(float(32 * a + 161), float(30 * b + 142), 23, 21, v, in);
                    rect(float(32 * a + 165), float(30 * b + 147), 23, 21, under);
                }
        }
        if (d.step > 0) colourList(d);
    }
    // F_28cac0: the panel's title, its choices, the one chosen on a widening plate.
    if (d.panel != Design::kMain) {
        const std::string t = word(kPanelTitles[d.panel - 1]);
        both(0, float(320 - width(0, t) / 2), 60, t, colour(251), colour(246));
    }
    struct Rows { uint32_t from; int n, y, step; };
    const int cars = int(d.cars.size());
    Rows rows{kMainItems, 9, 66, 24};
    switch (d.panel) {
    case Design::kPattern: rows = {kPatternItems, d.patterns, 100, 30}; break;
    case Design::kColour: rows = {kEditItems, 2, 95, 26}; break;
    case Design::kUserSet: rows = {kSetItems, 3, 114, 46}; break;
    case Design::kSamples: rows = {kSampleItems, 4, 100, 30}; break;
    case Design::kCar: rows = {0, cars, 100, 24}; break;
    case Design::kWheel: rows = {kWheelItems, 3, 100, 30}; break;
    default: break;
    }
    auto item = [&](int k) { return d.panel == Design::kCar ? word(kCarNames + uint32_t(24 * d.cars[size_t(k)])) : word(rows.from + uint32_t(15 * k)); };
    for (int k = 0; k < rows.n; ++k) both(6, 46, float(rows.y + rows.step * k), item(k), colour(k == d.at ? 248 : 251), colour(246));
    if (d.at < rows.n) {
        const float y = float(rows.y + rows.step * d.at);
        sprite(95, 14, y - 2, colour(251));
        const int w = f2i(ease(d.count, 18, float(width(6, item(d.at)))));
        const uint32_t wide = less(colour(251), away(d.count));
        sprite(82, 35, y - 4, wide, float(w + 12));
        sprite(86, float(w + 47), y - 4, wide);
        // Then the same place dark (F_258330 takes 80 from the colour).
        const uint32_t c = colour(251);
        auto part = [&](int k) { const int v = int(c >> k & 255); return uint32_t(v < 80 ? 0 : v - 80) << k; };
        const uint32_t dim = part(24) | part(16) | part(8) | (c & 255);
        sprite(83, 35, y - 4, dim, float(w + 12));
        sprite(87, float(w + 47), y - 4, dim);
    }
    // F_28c758: the bar.
    vectorText(word(kPaintWord), 24, 34, 0.56f, colour(243), 0xb3);
    const std::string car = word(kCarNames + uint32_t(24 * d.car));
    text(6, float(210 - width(6, car) / 2), 17, car, colour(251));
    for (int i = 0; i < 4; ++i) {
        sprite(91, float(278 + 27 * i), 10, colour(251));
        chip(float(278 + 27 * i), 10, d.design.colours[set][i]);
    }
    text(5, 388, 10, word(kPatternWord), colour(251));
    text(0, 406, 24, word(kPatternNames + uint32_t(12 * d.design.pattern)), colour(251));
    text(6, 534, 10, word(kUserSetWord), colour(251));
    text(0, 572, 24, std::string(1, char('A' + set)), colour(251));
    for (int k = 0; k < 3; ++k) line(left, float(39 + 4 * k), right, float(39 + 4 * k), colour(243), colour(243));
    rect(left, 0, right - left, 48, 0x00000080u);
    // Lines over the car, two of every four, the first of them fading as a colour is opened.
    const uint32_t first = less(colour(143), f2i(ease(d.open, 18, 28)));
    for (int y = 0; y < 448; y += 4) {
        line(left, float(y), right, float(y), first, first);
        line(left, float(y + 2), right, float(y + 2), colour(142), colour(142));
    }
    release();
    panel();
    guide(d.guide);
    info(d.info, kDesignMessages);
}

void Menus::number(const Number& n) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    hold();
    if (n.fade > 0) rect(left, 0, right - left, 448, uint32_t(n.fade));
    text(0, left + 10, 70, word(kSelectNumber), colour(251));
    const std::string ok = word(kNumberOk);
    if (n.column == 0) {
        sprite(95, 42, 124, colour(251));
        const uint32_t c = less(colour(251), away(n.count));
        const int w = f2i(ease(n.count, 18, float(width(0, ok))));
        sprite(82, 60, 122, c, float(w + 12));
        sprite(86, float(w + 72), 122, c);
    }
    text(0, 72, 126, ok, colour(n.column == 0 ? 248 : 251));
    // Black at the top and the foot, thinning towards the middle.
    auto shade = [&](float y0, float y1, uint32_t a0, uint32_t a1) {
        newCall();
        const float p[12] = {left, y0, right, y0, left, y1, right, y0, left, y1, right, y1};
        const uint32_t a[3] = {a0, a0, a1}, b[3] = {a0, a1, a1};
        triangle(p, a);
        triangle(p + 6, b);
    };
    rect(left, 0, right - left, 40, 0x80u);
    shade(40, 160, 0x80, 0);
    rect(left, 388, right - left, 60, 0x80u);
    shade(268, 388, 0, 0x80);
    auto mix = [&](int from, int to, int t, int of) {
        const uint32_t a = colour(from), b = colour(to);
        uint32_t out = 0;
        for (int k = 0; k < 32; k += 8) out |= uint32_t((int(b >> k & 255) - int(a >> k & 255)) * t / of + int(a >> k & 255)) << k;
        return out;
    };
    const uint32_t plain = colour(243) & 0xffffff00u;
    for (int k = 0; k < 2; ++k) {
        const uint32_t c = plain | uint32_t(n.lit[k] * 128 / 20);
        const float x = k ? 424.f : 298.f, moved = float((10 - std::abs(n.roll[k])) * 2 % 4);
        if (n.lit[k] > 0)
            for (int y = 0; y < 448; y += 4) {
                line(x, float(y) + moved, x + 3, float(y) + moved, c, c);
                line(x + 126, float(y) + moved, x + 129, float(y) + moved, c, c);
            }
    }
    vectorText(word(kNumberNo), 111, 245, 2, colour(243), 0xb3);
    // F_2b6348: a figure on its drum, 36 degrees from the next, 75 out from the middle.
    auto figure = [&](float x, int f, float turn, uint32_t col) {
        const int g = (f % 10 + 10) % 10 + 15;
        const uint32_t count = logoFont_.size() >= 4 ? u32(logoFont_.data()) : 0;
        if (uint32_t(g) >= count) return;
        const float c = std::cos(turn), s = std::sin(turn);
        newCall();
        size_t at = u32(&logoFont_[4 + 4 * size_t(g)]);
        const int strips = u16(&logoFont_[at]);
        at += 4;
        for (int i = 0; i < strips && at + 4 <= logoFont_.size(); ++i) {
            const uint32_t m = u32(&logoFont_[at]);
            at += 4;
            if (at + 8 * size_t(m) > logoFont_.size()) return;
            float p[6] = {};
            for (uint32_t j = 0; j < m; ++j, at += 8) {
                std::rotate(p, p + 2, p + 6);
                p[4] = x + float(int16_t(u16(&logoFont_[at]))) / 16 * 2.2f;
                p[5] = 243 + (float(int16_t(u16(&logoFont_[at + 2]))) / 16 * 0.92f * c + 75 * s) * 2.2f;
                const uint32_t cs[3] = {col, col, col};
                if (j >= 2) triangle(p, cs);
            }
        }
    };
    for (int k = 0; k < 2; ++k) {
        const float x = k ? 488.f : 362.f, step = 0.628318548f;
        const int roll = n.roll[k], value = k ? n.value % 10 : n.value / 10;
        const int centre = roll < 0 ? value + 1 : value, t = roll < 0 ? 10 + roll : roll;
        const float turn = roll ? float(t) * step / 10 : 0;
        const uint32_t on = mix(243, 240, n.lit[k], 20);
        // Going down the middle one loses its colour to the one coming; going up it takes it.
        const uint32_t mid = roll ? mix(240, 243, t, 10) : on, before = roll ? mix(243, 240, t, 10) : colour(243);
        figure(x, centre, turn, mid);
        figure(x, centre + 1, turn + step, colour(243));
        figure(x, centre - 1, turn - step, before);
        if (roll) figure(x, centre - 2, turn - 2 * step, plain | uint32_t(t * 127 / 10));
    }
    lines(128);
    rect(left, 0, right - left, 448, 0x20u);
    tiles(n.frame);
    release();
    panel();
    guide(n.column == 0 ? 1 : 10);
    info(n.info, kDesignMessages);
}

void Menus::raceHeading(const std::string& subtitle) {
    if (subtitle.empty()) return;
    newCall();
    quad(Renderer::kMenuLogo, 120, 10, 396, 24, 0, 0, 396, 24, 396, 24, colour(251));
    text(7, float(320 - width(7, subtitle) / 2), 38, subtitle, 0xe0e0e080u);
    line(80, 35, 560, 35, colour(243), colour(243));
}

void Menus::choices(const std::vector<Result::Item>& items, int at, int count) {
    if (at < 0 || at >= int(items.size())) return;
    auto row = [](int k) { return k < 2 ? 102 + 28 * k : 200 + 28 * k; };
    for (int k = 0; k < int(items.size()); ++k) text(7, 46, float(row(items[size_t(k)].row)), items[size_t(k)].name, colour(k == at ? 232 : 235));
    const Result::Item& on = items[size_t(at)];
    const int y = row(on.row), w = f2i(ease(count, 18, float(width(7, on.name))));
    sprite(170, 12, float(y), colour(235));
    const uint32_t c = less(colour(235), away(count));
    sprite(166, 35, float(y - 4), c, float(w + 12));
    sprite(168, float(w + 47), float(y - 4), c);
}

void Menus::award(const Award& a) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    hold();
    if (a.fade > 0) rect(left, 0, right - left, 448, uint32_t(a.fade));
    raceHeading(a.subtitle);
    if (a.words > 0) {
        const MenuArt::Sprite& s = art_.sprite(MenuArt::kSecond + 268);
        newCall();
        quad(float(168 + s.x + 1), float(a.wordsY + s.y + 1), float(s.w), float(s.h), float(s.u), float(s.v), float(s.w), float(s.h), less(colour(251), 127 - a.words));
    }
    if (!a.items.empty()) {
        std::vector<Result::Item> items;
        for (size_t k = 0; k < a.items.size(); ++k) items.push_back({int(k), a.items[k]});
        choices(items, a.at, a.count);
    }
    if (a.ask) {  // F_26ad30
        text(6, 311, 137, word(kSaveGame), colour(251));
        text(7, 366, 171, word(kSaveYes), colour(a.yes ? 248 : 251));
        text(7, 373, 197, word(kSaveNo), colour(a.yes ? 251 : 248));
        sprite(170, 342, a.yes ? 171.f : 195.f, colour(235));
        vignette(200, 120, 393, 187);
        lines(128);
        rect(left, 0, right - left, 448, colour(129));
    }
    release();
    panel();
    guide(a.ask || a.items.size() > 1 ? 8 : 11);
    raceInfo(a.info);
}

// F_27e568 (the car) and F_27ebe0 (the engine), in their order. The name comes in over 64
// frames, right against 600; the rest is laid against 620 on the right, the words to the left.
void Menus::presentation(const Present& p) {
    if (!ready()) return;
    const uint8_t* bodies = words_->table(kBodyRows);
    const uint8_t* engines = words_->table(kEngineRows);
    if (!bodies || !engines) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), lx = left, rx = right - 640;
    const uint8_t* row = p.engine ? engines + uint32_t(p.engineId) * 46 : bodies + uint32_t(p.body) * 24;
    char b[64];
    auto fill = [&](uint32_t format, const char* s, int n) {
        const std::string f = word(format);
        if (s) std::snprintf(b, sizeof b, f.c_str(), s);
        else std::snprintf(b, sizeof b, f.c_str(), n);
        return std::string(b);
    };
    auto against = [&](int font, float y, const std::string& s, uint32_t c) { text(font, rx + float(620 - width(font, s)), y, s, c); };
    hold();
    if (p.fade > 0) rect(left, 0, right - left, 448, uint32_t(p.fade));
    const int by = f2i(127.f - ease(p.frame, 64, 127));
    const std::string name = p.engine ? word(kEngineRows + uint32_t(p.engineId) * 46 + 1) : word(kBodyRows + uint32_t(p.body) * 24);
    const float x = 600.f - vectorWidth(name, 0.8078f);
    const std::string maker = word(kMakers + 8 * uint32_t(int8_t(row[11])));
    text(0, rx + x - float(width(1, maker)) - 20, 39, maker, colour(251));
    vectorText(name, rx + x, 50, 0.8078f, less(colour(240), by), 0xb0);
    const uint32_t c243 = colour(243);
    // The engine's line comes out of nothing: 0x80 more in the alpha's byte.
    line(lx + 10, 54, rx + 630, 54, p.engine ? (c243 & 0xffffff00u) | ((c243 + 0x80) & 0xff) : colour(246), c243);
    // "GRADE   %s" in white, then the grade over its end in its own colour.
    const int grade = int(int8_t(row[p.engine ? 12 : 13]));
    const std::string gradeName = word((p.engine ? kEngineGrades : kGrades) + 12 * uint32_t(grade));
    const std::string gradeLine = fill(kGradeLine, gradeName.c_str(), 0);
    text(6, rx + float(620 - width(6, gradeLine)), 62, gradeLine.substr(0, 6), colour(251));
    against(6, 62, gradeName, colour(p.engine && grade == 3 ? 252 : 121 + grade));
    if (!p.engine) {
        against(6, 78, word(row[12] ? kGrip : kDrift), colour(251));
        const uint32_t labels[3] = {kLength, kWidth, kHeight};
        for (int i = 0; i < 3; ++i) {
            const float y = float(94 + 16 * i);
            text(6, rx + 418, y, word(labels[i]), colour(251));
            text(6, rx + 532, y, word(kColon), colour(251));
            against(6, y, fill(kMillimetres, nullptr, int16_t(u16(row + 16 + 2 * i))), colour(251));
        }
    } else {
        against(6, 78, word(kEngineRows + uint32_t(p.engineId) * 46 + 13), colour(251));
        text(6, rx + 384, 94, word(kDisplacement), colour(251));
        against(6, 94, fill(kCc, nullptr, int16_t(u16(row + 38))), colour(251));
        text(6, rx + 381, 110, word(kTransmission), colour(251));
        against(6, 110, word(kGearboxes + 8 * uint32_t(int8_t(row[36]))), colour(251));
        text(6, rx + 437, 126, word(kOperate), colour(251));
        const std::string drive = word(kDrives + 8 * uint32_t(int8_t(row[35])));
        text(6, rx + float(580 - width(6, drive) / 2), 126, drive, colour(251));
    }
    line(lx + 10, 400, rx + 630, 400, c243, c243);
    if (!p.demo) {
        text(0, lx + 20, 382, word(p.engine ? kNewEngine : kNewCar), colour(251));
        const std::string go = word(p.engine ? kFireUp : kReady);
        text(0, lx + float(160 - width(2, go) / 2), 406, go, colour(251));
    }
    release();
}

}  // namespace rrv
