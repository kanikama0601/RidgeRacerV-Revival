#include "game/menus.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "data/bytes.h"
#include "data/gsmem.h"
#include "game/ease.h"

namespace rrv {
namespace {
// Addresses of the executable's words and tables.
constexpr uint32_t kTitle = 0x32c218, kMainMenu = 0x32c228, kTicker = 0x32bdb8;
constexpr int kTickerLines = 20, kTickerStride = 56;
constexpr uint32_t kAdvances = 0x305b90;      // each font's steps, 96 to a font, by its number mod 12
constexpr uint32_t kGlyphSteps = 0x306130;    // the information's first 95 letters'; the rest are 16
constexpr uint32_t kLogoSteps = 0x307ed0;     // the team's name's letters', as floats, from ' '
constexpr uint32_t kTeamColours = 0x3043f8;   // a new team's colours: four of red, green, blue
constexpr uint32_t kDistanceWord = 0x32b6a0, kKm = 0x332990;
constexpr uint32_t kGuideWords[4] = {0x32ec40, 0x32ec88, 0x32ecb0, 0x333248};
// Entries of R5.ALL: the table of colours (after a head of 32), the moving pictures of the
// choices, the team's name's letters, the information's messages.
constexpr int kColourFile = 510, kIntroFontFile = 513, kClipFile = 682, kLogoFile = 511, kMessageFile = 526, kIntroPosFile = 1134;
constexpr uint32_t kIntroSubtitles = 0x304358, kIntroRounds = 0x3133f8;
constexpr uint32_t kBgmNames = 0x311390, kBgmTracks = 0x311480, kBgmMute = 0x329c78, kRandomPlay = 0x329c88, kBgmFormat = 0x329c98;
constexpr uint32_t kTodNames = 0x32c7b0, kTodFormat = 0x32c7c8, kLapLenFormat = 0x32c7e0;
constexpr uint32_t kCells = 0x3060d0;        // each font's width, height and columns, by its number mod 12
constexpr uint32_t kSpriteTable = 0x3044f8;  // the pictures: TEX0, then where they go and lie, 24 bytes each
constexpr int kFirstClip = 3;  // of 682's parts: those before are how it is sent
// SELECT COURSE: each course's name, length and its sectors' lengths (36 bytes each); its
// pictures (bundle 681: the names, then the plans, then the views, seven of each), kept here
// two courses at a time; the names its records begin with (9 letters each) and their times,
// of a lap and of the race, 14 courses to a class.
constexpr uint32_t kCourseTable = 0x304068, kRecordNames = 0x32c3b0, kLapRecords = 0x30a3f8, kTotalRecords = 0x30a4a0;
constexpr int kCourseFile = 681, kCoursePage = 1024, kSlotHeight = 512;
constexpr int kNameSprite = 47, kPlanSprite = 34, kViewSprite = 41;
// Its words, with the executable's codes: 7 begins and ends numbers.
constexpr uint32_t kTaWords = 0x32c2a0, kSelectCourse = 0x32c2a0, kSelectInfo = 0x32c2b0, kLapLength = 0x32c2c8, kLaps = 0x32c2e0,
                   kTotalRecord = 0x32c2f0, kSpeed = 0x32c300, kLapRecord = 0x32c310, kSector = 0x32c370, kTime = 0x32c260,
                   kPlace = 0x3329b8, kFirstPlace = 0x3329c0;
constexpr uint32_t kRankings[3] = {0x32c320, 0x32c338, 0x32c350};  // of the race, of a lap, of the fastest lap
constexpr int kPictureW = 640, kPictureH = 160;
// SELECT GRAND PRIX: the GPs' names (the career's five at a time, BASIS first), rules, courses,
// qualifying places and laps, each GP's class; the classes' names (9 letters each); the steps
// between the letters of "Round "; its words; the ring and the dot of its rounds (file 764).
constexpr uint32_t kGpNames = 0x3043b8, kGpRules = 0x3043a0, kGpCourses = 0x304168, kGpQualify = 0x3042b8, kGpLaps = 0x304318,
                   kGpClasses = 0x32aca0, kClassNames = 0x32ab20, kRoundSteps = 0x32ac90;
constexpr uint32_t kSelectGp = 0x32ab40, kSelectClass = 0x32ab58, kClassNotes[2] = {0x32ab68, 0x32aba8}, kClassWord = 0x3327b0,
                   kGpWord = 0x3327c0, kUnavailable = 0x32abe0, kOneSeries = 0x32abf0, kSponsors[3] = {0x32ac00, 0x32ac38, 0x32ac68},
                   kClassLine = 0x32acd8, kRuleLine = 0x32ace8, kEntryLine = 0x32acf8, kLapLengthLine = 0x32ad08, kLapLine = 0x32ad20,
                   kQualifyLine = 0x32ad30;
constexpr int kRingFile = 764;
// NEW ENTRY (F_2836b8, F_2837c8): its heading and the line under it, SELECT DIFFICULTY, the
// difficulties' names (8 letters each: HARD, NORMAL, EASY). SAVE DATA? and its OK and NO
// (F_285548, state 5).
constexpr uint32_t kNewEntryWord = 0x32cf20, kNewEntryLine = 0x32cf30, kSelectDifficulty = 0x32cf70, kDifficultyNames = 0x32cf58,
                   kSaveData = 0x32d0b8, kEntryOkWord = 0x332a98, kSaveNoWord = 0x332ab0;
// The names' and the paint's (F_283ac8, F_283e10, F_284028, F_284588): the headings of the four
// steps, the names' labels, the lines under the band, TYPE %c, BS and EXIT.
constexpr uint32_t kTeamNameEntry = 0x32cf88, kDriverNameEntry = 0x32cf98, kTeamNameWord = 0x32cfb0, kDriverNameWord = 0x32cfc0,
                   kTeamNameLine = 0x32cfd0, kSelectTeamPaint = 0x32cfe0, kDriverNameLine = 0x32cff8, kStartYourTeam = 0x32d008,
                   kTypeWord = 0x332aa8, kBsWord = 0x332a90, kExitWord = 0x332aa0;
// The card's YES and NO (F_2a9fc8).
constexpr uint32_t kBigYes = 0x332e00, kBigNo = 0x332e08;
// WELCOME's three lines (F_24dd80).
constexpr uint32_t kWelcomeLines[3] = {0x329b40, 0x329b90, 0x329bd0};
// "NOW LOADING...%c" and the marks put in for its %c.
constexpr uint32_t kNowLoading = 0x32c530, kLoadingMarks = 0x3329f8;
// Animated "Now Loading" (F_245c48 / F_245ac8 / F_2443f8 / F_2442c0).
constexpr uint32_t kLoadGlyphs = 0x302cd8u, kLoadKeyframes = 0x31e120u, kLoadTexPacket = 0x31e180u;
constexpr size_t kLoadTexBytes = 0x2030u;
constexpr int kLoadGlyphCount = 10, kLoadTexW = 512, kLoadTexH = 32, kLoadUsedW = 496;
// SELECT SAVE FILE and SELECT LOAD FILE (F_2ad418, F_2af120); a file's words (F_2a9510): its
// number, DATA EMPTY, the difficulties' names in lower case, then its lines.
constexpr uint32_t kSelectSaveFile = 0x32e4c0, kSelectLoadFile = 0x32e668, kFileWord = 0x332dc0, kDataEmpty = 0x32e0a8,
                   kFileDifficulties = 0x332dc8, kDifficultyLine = 0x32e0c8, kDistanceLine = 0x32e0d8, kCarsLine = 0x32e0f0,
                   kEnginesLine = 0x32e100;
constexpr int kMemoryCardMessages = 13;  // the part of bundle 526 the files' screens take (0x1e2ef5c)
constexpr int kGpMessages = 1;  // the part of bundle 526 its screen takes for its information (F_281f58)
// SELECT T.A. CLASS (F_280840): the classes' names (9 letters each), title, heading, notes.
constexpr uint32_t kTaClassNames = 0x32cb20, kSelectTaClass = 0x32cb40, kTaSelectClass = 0x32cb58,
                   kTaClassNotes[3] = {0x32cb68, 0x32cbb8, 0x32cc08};
constexpr int kTaMessages = 3;  // part 3 of bundle 526 (F_2827f8)
// SELECT Time of Day (F_2792a0) & SELECT Car Class (F_280340) for Free Run.
constexpr uint32_t kSelectTimeOfDay = 0x32c398, kCarClassNames = 0x32cad0, kSelectCarClass = 0x32cb08;
constexpr int kTodSprite = 43, kTodWordSprite = 44, kCarClassSprite = 96;
constexpr int kFreeRunMessages = 4;  // part 4 of bundle 526 (F_282d78)
constexpr int kDuelMessages = 2;     // part 2 (F_2824a8)
// SELECT DUEL's words (F_27fc00): the five duels' names, its title, its information's heading,
// the course and laps, and "VS".
constexpr uint32_t kDuelNames = 0x32ca40, kSelectDuel = 0x32ca90, kDuelInfoWord = 0x32caa0, kDuelCourseWord = 0x32cab0, kDuelLapsWord = 0x32cac0, kVsWord = 0x332a40;
// SELECT YOUR CAR: entries, bodies, engines, transmission gear counts & labels, and strings.
constexpr uint32_t kCarEntries = 0x303848, kCarBodies = 0x303990, kCarEngines = 0x303b88, kGearCounts = 0x32ae40;
constexpr uint32_t kSelectCar = 0x32ae30, kCarLen = 0x32ae60, kCarWidth = 0x32ae78, kCarTrans = 0x32ae90, kCarSpeed = 0x32aea8;
constexpr uint32_t kEngineNames[4] = {0x32aec0, 0x32aed0, 0x32aee0, 0x32af50};
constexpr uint32_t kEnginePrefix[4] = {0x32af40, 0x332810, 0x332818, 0x332820};
constexpr uint32_t kTransNames = 0x32af10, kTransWord = 0x32af60, kDash = 0x3327e0, kAtWord = 0x3327f0, kMtWord = 0x3327f8,
                   kExtraTag = 0x332800, kPlusWord = 0x332808, kOkWord = 0x332828;
constexpr int kCarMessages = 9;

// The original gives its colours as the GS takes them, alpha first; here red is first.
constexpr uint32_t gs(uint32_t abgr) { return (abgr & 0xff) << 24 | (abgr >> 8 & 0xff) << 16 | (abgr >> 16 & 0xff) << 8 | abgr >> 24; }
constexpr uint32_t kWhite = gs(0x8079797a), kBlack = gs(0x80000000), kOrange = gs(0x80005980), kPlate = gs(0x40000000), kDot = gs(0x60000000),
                   kGreen = gs(0x80007300), kGrey = gs(0x80808080);
constexpr uint32_t kOff = 0x7a797938, kOffShadow = 0x00000038;  // here: what cannot be chosen

// The words at the foot of the main menu run up two eighths of a row each frame, a line
// every 104, and come in and go out over these heights.
constexpr int kTickerFrom = 3576, kTickerLine = 104, kTickerTop = 3448, kTickerFull = 3200, kTickerFullTo = 2784, kTickerGone = 2688;
int tickerAlpha(int y) {
    static const uint8_t kOut[12] = {0x08, 0x11, 0x1a, 0x23, 0x2c, 0x35, 0x3e, 0x46, 0x4e, 0x54, 0x57, 0x58};
    static const uint8_t kIn[31] = {0x59, 0x58, 0x57, 0x57, 0x55, 0x54, 0x53, 0x50, 0x4e, 0x4b, 0x48, 0x45, 0x42, 0x3e, 0x3b, 0x37,
                                    0x34, 0x30, 0x2c, 0x29, 0x25, 0x22, 0x1e, 0x1a, 0x17, 0x13, 0x0f, 0x0c, 0x08, 0x05, 0x01};
    if (y < kTickerGone || y >= kTickerTop) return 0;
    if (y < kTickerFullTo) return kOut[(y - kTickerGone) / 8];
    if (y < kTickerFull) return 0x59;
    return kIn[(y - kTickerFull) / 8];
}

// The executable's words for numbers, filled in as its sprintf would. Only its numbers, %d and
// %f with their flags, are taken; anything else is left out.
std::string fill(const std::string& f, std::initializer_list<double> values) {
    std::string out;
    auto v = values.begin();
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '%') { out += f[i]; continue; }
        size_t j = i + 1;
        while (j < f.size() && j - i < 8 && std::strchr("0123456789.-+ #", f[j])) ++j;
        if (j >= f.size()) break;
        if ((f[j] == 'd' || f[j] == 'f') && v != values.end()) {
            char spec[16], b[64];
            std::snprintf(spec, sizeof spec, "%.*s", int(j - i + 1), f.c_str() + i);
            if (f[j] == 'd') std::snprintf(b, sizeof b, spec, int(*v++));
            else std::snprintf(b, sizeof b, spec, *v++);
            out += b;
        } else if (f[j] == '%') out += '%';
        i = j;
    }
    return out;
}

// The executable's word for a name, filled in as its sprintf would.
std::string named(const std::string& f, const std::string& name) {
    const size_t at = f.find("%s");
    return at == std::string::npos ? f : f.substr(0, at) + name + f.substr(at + 2);
}

// The original's float to integer: towards zero.
int f2i(float f) { return int(f); }

// A bundle's part `k`: where it starts and how long it is; false if there is no such.
bool part(const std::vector<uint8_t>& d, uint32_t k, size_t& from, size_t& size) {
    const uint32_t count = d.size() >= 4 ? u32(d.data()) : 0;
    if (k >= count || d.size() < 8 + 4 * size_t(count)) return false;
    from = u32(&d[4 + 4 * k]);
    const size_t to = k + 1 < count ? u32(&d[8 + 4 * k]) : d.size();
    if (from > to || to > d.size()) return false;
    size = to - from;
    return true;
}
}  // namespace

bool Menus::load(Disc& disc) {
    Page page;
    if (!art_.load(disc, page)) return false;
    advances_ = disc.table(kAdvances);
    glyphSteps_ = disc.table(kGlyphSteps);
    logoSteps_ = disc.table(kLogoSteps);
    const uint8_t* team = disc.table(kTeamColours);
    if (!advances_ || !glyphSteps_ || !logoSteps_ || !disc.table(kLogoSteps - 128) || !team) return false;
    if (!disc.load(kColourFile, colours_) || colours_.size() < 32 + 256 * 4) return false;
    if (!disc.load(kClipFile, clips_) || !disc.load(kLogoFile, logoFont_) || !disc.load(kMessageFile, messages_) || !disc.load(kRingFile, ringFont_))
        return false;
    disc.load(kIntroFontFile, introFont_);
    disc.load(kIntroPosFile, introPos_);
    cells_ = disc.table(kCells);
    sprites_ = disc.table(kSpriteTable);
    courseTable_ = disc.table(kCourseTable);
    if (!cells_ || !sprites_ || !courseTable_ || !disc.table(kTaWords) || !disc.load(kCourseFile, coursePictures_)) return false;
    words_ = &disc;
    // The three lines take a new team's first colour, its second, then its first, each 30
    // brighter.
    teamColours_.clear();
    for (int i : {0, 1, 0}) {
        const uint8_t* c = team + 3 * i;
        teamColours_.push_back(uint32_t(c[0] + 30) << 24 | uint32_t(c[1] + 30) << 16 | uint32_t(c[2] + 30) << 8 | 0x80);
    }
    for (int i = 0; i < 4; ++i) guideWords_[i] = disc.text(kGuideWords[i]);
    distanceWord_ = disc.text(kDistanceWord);
    kmWord_ = disc.text(kKm);
    title_ = disc.text(kTitle);
    mainMenu_ = disc.text(kMainMenu);
    ticker_.clear();
    for (int i = 0; i < kTickerLines; ++i) ticker_.push_back(disc.text(kTicker + uint32_t(i * kTickerStride)));
    // Where the original ends the two plates, past the end of their words.
    titleEnd_ = 257 - 20 - art_.width(2, title_.c_str());
    labelEnd_ = 193 - 90 - art_.width(6, mainMenu_.c_str());
    r_.setHudPage(Renderer::kMenu, page);
    picture_ = {kPictureW, kPictureH, false, std::vector<uint32_t>(size_t(kPictureW) * kPictureH)};
    r_.setHudPage(Renderer::kMenuPicture, picture_);
    pictureClip_ = pictureFrame_ = -1;
    coursePage_ = {kCoursePage, kCoursePage, false, std::vector<uint32_t>(size_t(kCoursePage) * kCoursePage)};
    r_.setHudPage(Renderer::kMenuCourse, coursePage_);
    r_.setHudPage(Renderer::kMenuLogo, {396, 24, false, std::vector<uint32_t>(396 * 24, 0u)});
    loadingReady_ = false;
    const uint8_t* loadTex = disc.table(kLoadTexPacket);
    const uint8_t* loadGlyphs = disc.table(kLoadGlyphs);
    const uint8_t* loadKeys = disc.table(kLoadKeyframes);
    if (loadTex && loadGlyphs && loadKeys && disc.table(kLoadTexPacket + kLoadTexBytes - 1)) {
        GsMem gs;
        if (gs.upload(loadTex, kLoadTexBytes) > 0) {
            const uint64_t tex0 = u64(loadGlyphs);
            Page loadPage{kLoadTexW, kLoadTexH, false, std::vector<uint32_t>(size_t(kLoadTexW) * kLoadTexH, 0u)};
            Sampler samp(gs, tex0, false);
            for (int y = 0; y < kLoadTexH; ++y) {
                for (int x = 0; x < kLoadUsedW; ++x) {
                    const uint32_t c = samp(uint32_t(x), uint32_t(y));
                    const uint32_t ca = (c >> 24) & 0xffu;
                    const uint32_t cr = ((c & 0xffu) * ca + 127u) / 255u;
                    const uint32_t cg = (((c >> 8) & 0xffu) * ca + 127u) / 255u;
                    const uint32_t cb = (((c >> 16) & 0xffu) * ca + 127u) / 255u;
                    loadPage.px[size_t(y) * kLoadTexW + size_t(x)] = cr | (cg << 8) | (cb << 16) | (ca << 24);
                }
            }
            r_.setHudPage(Renderer::kMenuLoading, loadPage);
            for (int i = 0; i < kLoadGlyphCount; ++i) {
                const uint8_t* g = loadGlyphs + size_t(i) * 32;
                loadGlyphs_[i] = {s16(g + 8), s16(g + 10), s16(g + 12), s16(g + 14),
                                  s16(g + 16), s16(g + 18), s16(g + 24), u16(g + 20), u16(g + 22)};
            }
            for (int i = 0; i < 4; ++i) {
                const uint8_t* k = loadKeys + size_t(i) * 16;
                loadKeys_[i] = {f32(k), f32(k + 4), f32(k + 8), f32(k + 12)};
            }
            loadingReady_ = true;
        }
    }
    slot_[0] = slot_[1] = -1;
    resetPanel();
    return true;
}

void Menus::resetPanel() {
    infoMessage_ = -1;
    guideWanted_ = guideShown_ = 0;
    guideStep_ = 9;
}

// ---- On the original's 640 by 448 screen, which filled a 4:3 one ----

void Menus::side(Side s) {
    scaleY_ = float(r_.height()) / 448;
    scaleX_ = float(r_.height()) * (4 / 3.f) / 640;
    const float spare = float(r_.width()) - 640 * scaleX_;
    x_ = s == Left ? 0 : s == Right ? spare : spare / 2;
}

void Menus::quad(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float uw, float vh, float pw, float ph, uint32_t colour) {
    const float x0 = x_ + x * scaleX_, y0 = y * scaleY_, x1 = x0 + w * scaleX_, y1 = y0 + h * scaleY_;
    auto corner = [&](bool right, bool low) {
        return Renderer::HudCorner{right ? x1 : x0, low ? y1 : y0, (right ? u + uw : u) / pw, (low ? v + vh : v) / ph, colour,
                                   {(u + 0.5f) / pw, (v + 0.5f) / ph, (u + uw - 0.5f) / pw, (v + vh - 0.5f) / ph}};
    };
    const Renderer::HudCorner a = corner(false, false), b = corner(true, false), c = corner(false, true), d = corner(true, true);
    const Renderer::HudCorner all[6] = {a, b, c, c, b, d};
    put(page, all, 6);
}

void Menus::put(Renderer::HudPage page, const Renderer::HudCorner* c, int n) {
    if (!holding_) { r_.hudTriangles(page, c, n); return; }
    if (newCall_ || held_.empty() || held_.back().page != page) held_.push_back({page, heldCorners_.size()});
    newCall_ = false;
    heldCorners_.insert(heldCorners_.end(), c, c + n);
}

void Menus::release() {
    holding_ = false;
    for (size_t i = held_.size(); i-- > 0;) {
        const size_t to = i + 1 < held_.size() ? held_[i + 1].from : heldCorners_.size();
        r_.hudTriangles(held_[i].page, &heldCorners_[held_[i].from], int(to - held_[i].from));
    }
    held_.clear();
    heldCorners_.clear();
}

void Menus::across(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float pw, float ph, uint32_t colour) {
    const float left = screenLeft(), right = screenRight();
    if (x > left) quad(page, left, y, x - left, h, u, v, 1, h, pw, ph, colour);
    quad(page, x, y, w, h, u, v, w, h, pw, ph, colour);
    if (x + w < right) quad(page, x + w, y, right - x - w, h, u + w - 1, v, 1, h, pw, ph, colour);
}

float Menus::screenRight() const { return (float(r_.width()) - x_) / scaleX_; }

// The original puts a sprite a row and a column before the place it is given.
void Menus::sprite(int id, float x, float y, uint32_t colour, float w, float du) {
    newCall();
    const MenuArt::Sprite& s = art_.sprite(id);
    const float uw = w < 0 ? float(s.w) : std::min(w, float(s.w));
    quad(x + float(s.x) - 1, y + float(s.y) - 1, uw, float(s.h), float(s.u) + du, float(s.v), uw, float(s.h), colour);
}

// Between two 7s the letters are numbers, each in the middle of a whole cell, 4 less apart.
float Menus::text(int font, float x, float y, const std::string& s, uint32_t colour) {
    newCall();
    const MenuArt::Font& f = art_.font(font);
    const float from = x;
    bool cells = false;
    for (char ch : s) {
        if (ch == 7) { cells = !cells; continue; }
        const int g = uint8_t(ch) - 32;
        if (g < 0 || g > 95) continue;
        const float at = cells ? x + float(f.w - f.advance[g]) / 2 : x;
        if (g) quad(at, y, float(f.w), float(f.h), float(f.u + g % f.columns * f.w), float(f.v + g / f.columns * f.h), float(f.w), float(f.h), colour);
        x += cells ? float(f.w - 4) : float(f.advance[g]);
    }
    return x - from;
}

int Menus::width(int font, const std::string& s) const {
    const int8_t* step = reinterpret_cast<const int8_t*>(advances_ + size_t(font % 12) * 96);
    int w = 0;
    bool cells = false;
    for (char ch : s) {
        if (ch == 7) cells = !cells;
        else if (cells) w += int(u16(cells_ + size_t(font % 12) * 2)) - 4;
        else if (uint8_t(ch) >= 32 && uint8_t(ch) < 128) w += step[uint8_t(ch) - 32];
    }
    return w;
}

void Menus::triangle(const float* xy, const uint32_t* colours) {
    Renderer::HudCorner c[3];
    const float u = art_.whiteU, v = art_.whiteV;
    for (int i = 0; i < 3; ++i) c[i] = {x_ + xy[2 * i] * scaleX_, xy[2 * i + 1] * scaleY_, u, v, colours[i], {u, v, u, v}};
    put(Renderer::kMenu, c, 3);
}

// A line of the original's, which the GS draws on its rows of two (it draws a field), to
// its end and not on it.
void Menus::line(float x0, float y0, float x1, float y1, uint32_t c0, uint32_t c1) {
    newCall();
    float ax, ay, bx, by;
    if (y0 == y1) {
        ax = std::min(x0, x1), bx = std::max(x0, x1);
        ay = float(int(y0) & ~1), by = ay + 2;
    } else {
        ax = x0, bx = x0 + 1;
        ay = float(int(std::min(y0, y1)) & ~1), by = float((int(std::max(y0, y1)) - 1) & ~1) + 2;
    }
    const bool along = y0 == y1;
    const uint32_t first = along && x1 < x0 ? c1 : c0, last = along && x1 < x0 ? c0 : c1;
    const float a[6] = {ax, ay, bx, ay, ax, by}, b[6] = {ax, by, bx, ay, bx, by};
    const uint32_t ca[3] = {first, along ? last : first, first}, cb[3] = {first, along ? last : first, along ? last : first};
    triangle(a, ca);
    triangle(b, cb);
}

void Menus::rect(float x, float y, float w, float h, uint32_t colour) {
    newCall();
    const float a[6] = {x, y, x + w, y, x, y + h}, b[6] = {x, y + h, x + w, y, x + w, y + h};
    const uint32_t c[3] = {colour, colour, colour};
    triangle(a, c);
    triangle(b, c);
}

uint32_t Menus::colour(int i) const {
    const uint8_t* c = &colours_[32 + size_t(i) * 4];
    return uint32_t(c[0]) << 24 | uint32_t(c[1]) << 16 | uint32_t(c[2]) << 8 | c[3];
}

// A plate's picture is its rounded start; one longer than it is drawn on with its middle.
void Menus::plate(int body, int end, float x, float y, float to) {
    const MenuArt::Sprite& s = art_.sprite(body);
    const float w = to - x;
    if (w <= float(s.w)) sprite(body, x, y, kPlate, w);
    else {
        const float round = float(s.h);
        sprite(body, x, y, kPlate, round);
        quad(x + round - 1, y + float(s.y) - 1, w - round, float(s.h), float(s.u) + round, float(s.v), float(s.w) - round, float(s.h), kPlate);
    }
    sprite(end, to, y, kPlate);
}

void Menus::quiet(const std::string& s, float x, float y8, int alpha) {
    if (alpha <= 0) return;
    // Drawn three times, an eighth of a row less than a row apart, and its name darker.
    const uint32_t side = uint32_t(std::max(0, alpha - 60)), name = uint32_t(std::max(0, alpha - 21));
    text(5, x, y8 / 8, s, 0x30303000 | uint32_t(alpha));
    for (float d : {6.f, -6.f}) text(5, x, (y8 + d) / 8, s, 0x30303000 | side);
    if (s.empty() || s[0] != '[') return;
    const std::string first = s.substr(0, s.find(']') + 1);
    for (float d : {6.f, -6.f}) text(5, x, (y8 + d) / 8, first, 0x1c1c1c00 | name);
}

void Menus::backdrop() {
    // The original's moving picture behind the menus is not drawn here.
    r_.rect(0, 0, float(r_.width()), float(r_.height()), 0x808080ff);
}

void Menus::header(const std::string& label) {
    side(Left);
    const float titleTo = 20 + art_.width(2, title_.c_str()) + titleEnd_, labelTo = 90 + art_.width(6, label.c_str()) + labelEnd_;
    plate(83, 87, 78, 36, labelTo);
    text(6, 90, 40, label, kGreen);
    plate(85, 89, 8, 10, titleTo);
    text(2, 20, 13, title_, kWhite);
    text(2, 20, 13, title_.substr(0, 1), kOrange);
}

// ---- The main menu, in the original's order of drawing ----

void Menus::top(int frame, int chosen) {
    if (!ready()) return;
    backdrop();
    side(Right);
    const float chosenY = float(128 + 60 * chosen);
    sprite(164, 528, chosenY, kBlack);
    for (int i = kTopItems - 1; i >= 0; --i) {
        const float y = float(128 + 60 * i);
        sprite(163, 528, y, i == chosen ? kOrange : kBlack);
        if (i == chosen) {
            sprite(151 + i, 2, y + 24, kBlack);
            sprite(151 + i, 0, y + 22, kWhite);
        } else {
            sprite(157 + i, 502, y + 27, kBlack);
            sprite(157 + i, 500, y + 25, kWhite);
        }
    }
    header(mainMenu_);
    // When the last line has gone the first comes again (an assumption: the original was not
    // watched that long).
    const int period = (kTickerLines * kTickerLine + kTickerFrom - kTickerGone) / 2, at = frame % period;
    for (int i = kTickerLines - 1; i >= 0; --i) {
        const int y = kTickerFrom + kTickerLine * i - 2 * at;
        quiet(ticker_[size_t(i)], 14, float(y), tickerAlpha(y));
    }
    side(Right);
    sprite(162, 544, 82, kDot);
    sprite(162, 544, 25, kDot);
    sprite(165, 484, 64, kBlack);
    sprite(165, 482, 62, kWhite);
}

// ---- The choice of mode ----

// The original's tiles fill its screen, ten across and eight down, each one of four turned
// on a step every two frames. Here they go on past its sides to fill a wider screen.
void Menus::tiles(int frame) {
    const float left = screenLeft(), right = screenRight();
    for (int c = int(std::floor(left / 64)); c * 64 < right; ++c)
        for (int r = 0; r < 8; ++r) {
            const int k = ((frame / 2 + c * 10 + r) % 4 + 4) % 4;
            sprite(116 + k, float(c * 64), float(r * 64), kGrey);
        }
}

// One frame of a choice's moving picture: runs of (index, more) bytes, then the palette's
// 1024 bytes the same way, its colours in the GS's order of a palette.
void Menus::picture(int clip, int frame, bool swap) {
    if (clip != pictureClip_ || frame != pictureFrame_ || swap != pictureSwap_) {
        pictureClip_ = clip;
        pictureFrame_ = frame;
        pictureSwap_ = swap;
        size_t from = 0, size = 0;
        if (!part(clips_, uint32_t(kFirstClip + clip), from, size) || size < 8) return;
        const uint8_t* e = &clips_[from];
        if (frame < 0 || uint32_t(frame) >= u32(e) || size < 8 + 4 * size_t(frame)) return;
        size_t at = u32(e + 4 + 4 * size_t(frame));
        std::vector<uint8_t> index(size_t(kPictureW) * kPictureH), palette(1024);
        for (std::vector<uint8_t>* to : {&index, &palette}) {
            for (size_t i = 0; i < to->size();) {
                if (at + 2 > size) return;
                const uint8_t v = e[at];
                const size_t n = size_t(e[at + 1]) + 1;
                at += 2;
                std::fill_n(to->begin() + std::ptrdiff_t(i), std::min(n, to->size() - i), v);
                i += n;
            }
        }
        if (swap)
            for (size_t i = 0; i < 1024; i += 4) std::swap(palette[i], palette[i + 1]);
        for (size_t i = 0; i < index.size(); ++i) {
            const int k = index[i], c = ((k & 0xe7) | (k & 8) << 1 | (k & 16) >> 1) * 4;
            const uint32_t a = palette[size_t(c + 3)] >= 0x80 ? 255 : palette[size_t(c + 3)] * 2u;
            auto part = [&](int j) { return (palette[size_t(c + j)] * a + 127) / 255; };
            picture_.px[i] = part(0) | part(1) << 8 | part(2) << 16 | a << 24;
        }
        r_.updateHudPage(Renderer::kMenuPicture, picture_);
    }
    across(Renderer::kMenuPicture, -1, 111, kPictureW, kPictureH, 0, 0, kPictureW, kPictureH, kGrey);
}

// A flat triangle pointing up, down, left or right from `x`, `y`.
void Menus::arrow(float x, float y, float size, int dir, uint32_t c) {
    float p[6];
    if (dir == 0 || dir == 1) {
        const float tip = 5 * size / 6;
        p[0] = x, p[1] = dir == 0 ? y - tip : y + tip, p[2] = x - size / 2, p[3] = y, p[4] = x + size / 2, p[5] = y;
    } else {
        p[0] = dir == 2 ? x - size : x + size, p[1] = y, p[2] = x, p[3] = y - size / 2, p[4] = x, p[5] = y + size / 2;
    }
    const uint32_t cs[3] = {c, c, c};
    triangle(p, cs);
}

// The team's name, in letters of flat strips, centred on `x`. The original measures it from
// its second letter to past its end, with what lies before the table for that end.
float Menus::vectorWidth(const std::string& s, float scale) const {
    auto step = [&](int c) { return f32(logoSteps_ + 4 * (int8_t(uint8_t(c) - 33) + 1)); };
    float w = 0;
    for (size_t i = 1; i <= s.size(); ++i) w += (step(i < s.size() ? s[i] : 0) + 90) * scale * 0.0625f;
    return w;
}

void Menus::vectorText(const std::string& s, float x, float y, float scale, uint32_t c243, int base) {
    if (s.empty()) return;
    newCall();
    auto step = [&](int c) { return f32(logoSteps_ + 4 * (int8_t(uint8_t(c) - 33) + 1)); };
    for (size_t i = 0; i < s.size(); ++i) {
        if (uint8_t(s[i]) > 32) strips(logoFont_, int(uint8_t(s[i])) - 33, x, y, scale, c243, base);
        if (i + 1 < s.size()) x += (step(s[i]) + step(s[i + 1]) + 180) * scale * 0.03125f;
    }
}

void Menus::logo(const std::string& name, float x, float y, float scale) {
    if (name.empty()) return;
    vectorText(name, x - vectorWidth(name, scale) * 0.5f, y, scale, colour(243));
}

// One letter of flat strips, at `x`, `y`, its sixteenths `scale` large and its height 0.92 of
// that. Its colours are of the table from 0xb3 on; the white of 243 is given, as the original
// lowers it before.
void Menus::strips(const std::vector<uint8_t>& font, int g, float x, float y, float scale, uint32_t c243, int base) {
    const uint32_t count = font.size() >= 4 ? u32(font.data()) : 0;
    if (g < 0 || uint32_t(g) >= count || font.size() < 8 + 4 * size_t(g)) return;
    size_t at = u32(&font[4 + 4 * size_t(g)]);
    const int n = at + 4 <= font.size() ? u16(&font[at]) : 0;
    at += 4;
    for (int s = 0; s < n && at + 4 <= font.size(); ++s) {
        const uint32_t k = u32(&font[at]);
        at += 4;
        if (at + 8 * size_t(k) > font.size()) return;
        // A strip: each corner after the second makes a triangle with the two before.
        float p[6] = {};
        uint32_t c[3] = {};
        for (uint32_t i = 0; i < k; ++i, at += 8) {
            std::rotate(p, p + 2, p + 6);
            std::rotate(c, c + 1, c + 3);
            p[4] = x + float(s16(&font[at])) / 16 * scale;
            p[5] = y + float(s16(&font[at + 2])) / 16 * 0.92f * scale;
            const int index = u16(&font[at + 6]) + base;
            c[2] = index == 243 ? c243 : colour(index);
            if (i >= 2) triangle(p, c);
        }
    }
}

// The team above: its number and name, its colours, how far it has driven.
void Menus::team(const Team& t) {
    const float scale = 0.535f;
    float w = 0;
    for (size_t i = 1; i <= t.name.size(); ++i) w += (f32(logoSteps_ + 4 * (int8_t(uint8_t(i < t.name.size() ? t.name[i] : 0) - 33) + 1)) + 90) * scale * 0.0625f;
    const float nameX = t.name.empty() ? 366 : 366 - w * 0.5f;
    const uint32_t km = t.metres / 1000;
    char b[64];
    if (km / 1000 == 0) std::snprintf(b, sizeof b, "%u", km);
    else if (km / 1000000 == 0) std::snprintf(b, sizeof b, "%u,%03u", km / 1000, km % 1000);
    else std::snprintf(b, sizeof b, "%u,%03u,%03u", km / 1000000, km / 1000 % 1000, km % 1000);
    const std::string distance = distanceWord_ + b + kmWord_;
    // It is placed by the steps of a font other than its own.
    text(5, float(620 - width(4, distance)), 54, distance, colour(251));
    line(190, 50, 553, 50, teamColours_[2], 0);
    line(141, 46, 513, 46, teamColours_[1], 0);
    line(164, 42, 533, 42, teamColours_[0], 0);
    std::snprintf(b, sizeof b, "no.%02d", t.number);
    text(1, float(int(nameX) - 108), 21, b, colour(251));
    logo(t.name, 366, 36, scale);
}

// The information: a message of the first of bundle 526's tables, typed out a little more
// each frame, each letter drawn three times a row apart and coming in over sixteen letters.
// F_250e68: the message's page `page` with its codes 38 to 57 filled in. Every code from 2 to
// 63 of the pages before (but each page's first) moves on the event's byte to use; a number
// begins it again at 0.
std::vector<uint16_t> Menus::expand(const uint8_t* table, size_t size, int message, int page) {
    std::vector<uint16_t> out;
    infoMore_ = false;
    const InfoData& d = infoData_;
    auto code = [&](size_t at) { return at + 2 <= size ? int(u16(table + at)) : 0; };
    auto byte = [&](int k) {  // 0x1e2dc40 + 4 * event + k
        const int i = 4 * (d.event - 1) + k;
        return d.event > 0 && d.events && i >= 0 && i < d.eventBytes ? int(d.events[i]) : 0;
    };
    const int count = int(u16(table));
    size_t at = u32(table + 4 + 4 * size_t(message));
    int t2 = 0;
    for (int p = 0; p < page && at < size; ++p) {
        int c = code(at);
        at += 2;
        if (c == 37) continue;
        do {
            c = code(at);
            at += 2;
            if (c >= 2 && c <= 63) ++t2;
        } while (c != 37 && at < size);
    }
    const uint8_t* letters = words_ ? words_->table(0x329e98) : nullptr;  // ' ' on, four bytes each
    auto letter = [&](char ch) { return letters && uint8_t(ch) >= 32 && uint8_t(ch) < 120 ? int(u16(letters + 4 * (uint8_t(ch) - 32))) + 64 : 64; };
    // The first word of each kind of name: kinds by code 40 to 57.
    auto base = [](int c) { switch (c) { case 40: return 65; case 41: return 68; case 42: return 85; case 43: return 89; case 44: return 92; case 50: return 60; case 51: return 35; case 57: return 80; default: return 0; } };
    while (at < size) {
        const int c = code(at);
        const bool name = c == 38, word = (c >= 40 && c <= 44) || c == 46 || c == 50 || c == 51 || c == 57;
        const bool number = c == 39 || c == 45 || (c >= 47 && c <= 49) || c == 52 || c == 56;
        if (name) {
            for (; t2 < int(d.team.size()) && d.team[size_t(t2)]; ++t2) out.push_back(uint16_t(letter(d.team[size_t(t2)])));
        } else if (number) {
            int v = 0;
            if (c == 39) v = int(d.metres / 1000);
            else if (c == 45 || c == 47 || c == 48) v = byte(t2);
            else if (c == 49) v = d.car;
            else if (c == 52) v = 3;
            else if (c == 56) v = d.chances;
            uint16_t digits[16];
            int n = 0;
            do { digits[n++] = uint16_t(v % 10 + 97); v /= 10; } while (v != 0 && n < 16);
            while (n > 0) out.push_back(digits[--n]);
            t2 = 0;
        } else if (word) {
            const int m = base(c) + byte(t2);
            ++t2;
            if (m < count && 8 + 4 * size_t(m) <= size)
                for (size_t w = u32(table + 4 + 4 * size_t(m)); code(w) != 0; w += 2) out.push_back(uint16_t(code(w)));
        } else {
            out.push_back(uint16_t(c));
        }
        if (c == 37) { infoMore_ = true; break; }
        if (c == 0) break;
        at += 2;
    }
    return out;
}

void Menus::info(int message, int which, int page) {
    size_t from = 0, size = 0;
    if (!part(messages_, uint32_t(which), from, size) || size < 4) return;
    const uint8_t* table = &messages_[from];
    if (message >= int(u16(table))) message = 0;
    if (message != infoMessage_ || which != infoPart_ || page != infoPage_ || infoAgain_) {
        infoMessage_ = message;
        infoPart_ = which;
        infoPage_ = page;
        infoAgain_ = false;
        infoShown_ = 0;
        infoSpeed_ = 11;
    }
    if (size < 8 + 4 * size_t(message)) return;
    const std::vector<uint16_t> codes = expand(table, size, message, page);
    const int shown = infoShown_ >> 4;
    int x = 80, y = 377;
    for (int i = 0; size_t(i) < codes.size();) {
        const int c = codes[size_t(i)];
        if (c == 1 || x >= 497) { x = 80; y += 17; }
        if (c >= 64) {
            const int g = c - 64, ahead = shown - i;
            const int alpha = ahead >= 16 ? 0x7f : (ahead * 8) & 0xff;
            if (g / MenuArt::kGlyphColumns < art_.glyphRows) {
                const float u = float(art_.glyphU + g % MenuArt::kGlyphColumns * MenuArt::kGlyph), v = float(art_.glyphV + g / MenuArt::kGlyphColumns * MenuArt::kGlyph);
                int dy = -1;
                for (int part : {35, 75, 35}) {
                    quad(float(x), float(y + dy++), 16, 16, u, v, 16, 16, uint32_t(int8_t(alpha) * part / 100) & 0xff);
                }
            }
            x += g < 95 ? u16(glyphSteps_ + 2 * size_t(g)) : 16;
        } else if (c >= 2 && c <= 11) infoSpeed_ = 4 * c - 3;
        else if (c == 12) infoSpeed_ *= 2;
        else if (c == 13) infoSpeed_ >>= 1;
        else if (c == 14) infoSpeed_ += 2;
        else if (c == 15) infoSpeed_ -= 2;
        if (c == 0 || c == 37 || ++i >= shown) break;
    }
    if (infoShown_ <= 0xea5f) infoShown_ = (infoShown_ + infoSpeed_) & 0xffff;
}

// The buttons' words under the panel. When they change the old fade out and the new in, a
// sixteenth of the way each frame.
void Menus::guide(int kind) {
    if (kind != guideWanted_) { guideWanted_ = kind; guideStep_ = -8; }
    const bool changing = guideStep_ <= 8;
    const int a = changing ? std::abs(guideStep_) << 4 : 0x80;
    if (changing && guideStep_ == 0) guideShown_ = guideWanted_;
    buttons(guideShown_, uint32_t(0x18181800) | uint32_t(a), uint32_t(a));
    if (changing) ++guideStep_;
}

void Menus::buttons(int kind, uint32_t c, uint32_t lines) {
    auto bar = [&](float x) { line(x + 1, 419, x + 1, 433, lines, lines); line(x, 419, x, 433, lines, lines); };
    auto ok = [&](float x) { text(15, x + 16, 421, guideWords_[1], c); sprite(77, x, 420, c); };
    auto cancel = [&](float x) { text(15, x + 16, 421, guideWords_[2], c); sprite(79, x, 420, c); };
    // F_2bf608's first two: left / right or up / down, ": Select".
    auto select = [&](float x, int first, int second) {
        text(15, x + 50, 421, guideWords_[0], c);
        sprite(second, x + 30, 420, c);
        sprite(75, x + 15, 420, c);
        sprite(first, x, 420, c);
    };
    if (kind == 1 || kind == 2) {
        cancel(350);
        bar(340);
        ok(216);
        bar(206);
        if (kind == 1) select(86, 71, 72);
        else select(86, 73, 74);
    } else if (kind == 11) {
        ok(86);
    } else if (kind == 12) {
        cancel(220);
        bar(210);
        ok(86);
    } else if (kind == 18) {
        // Its fifth: down, ": Next".
        cancel(304);
        bar(294);
        ok(170);
        bar(160);
        text(15, 101, 421, guideWords_[3], c);
        sprite(74, 86, 420, c);
    }
}

// Drawn from the bottom up, the reverse of the original's order of calls. On a wider screen
// what is centred stays in the middle; the background, the band of the picture and the panel
// reach out to the sides, and the arrows keep their distance from them.
void Menus::modes(const Modes& m, const Team& t) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    // Behind: the tiles, darkened and lined. Here these reach past the original's sides.
    tiles(m.frame);
    rect(left, 0, wide, 448, colour(129));
    for (int y = 444; y >= 0; y -= 4) line(left, float(y), left + wide, float(y), colour(128), colour(128));
    rect(left, 0, wide, 448, colour(135));
    line(left, 271, left + wide, 271, colour(246), colour(246));
    line(left, 109, left + wide, 109, colour(246), colour(246));
    picture(m.clip, m.counter / 2, m.swap);
    auto centred = [&](int font, float y, const std::string& s) { text(font, float(320 - width(font, s) / 2), y, s, colour(251)); };
    centred(5, 322, m.notes[1]);
    centred(5, 308, m.notes[0]);
    centred(7, 288, "\"" + m.name + "\"");
    line(128, 103, 512, 103, colour(243), colour(243));
    centred(1, 86, m.title);
    arrow(right - 640 + 567, 194, 28, 3, kBlack);
    arrow(left + 86, 194, 28, 2, kBlack);
    if (m.fade > 0) rect(left, 0, wide, 448, uint32_t(m.fade));
    // Above that fade: the panel with its buttons, its words, and the team.
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(1);
    info(m.info);
    team(t);
    if (m.out > 0) rect(left, 0, wide, 448, uint32_t(m.out));
}

// ---- Laid out here ----

void Menus::list(const std::string& label, const std::vector<Item>& items, int chosen, const std::string& note) {
    if (!ready()) return;
    backdrop();
    header(label);
    side(Left);
    for (size_t i = 0; i < items.size(); ++i) {
        const Item& it = items[i];
        const float y = float(96 + 36 * int(i));
        const bool on = int(i) == chosen;
        sprite(162, 26, y - 4, on ? kOrange : kDot);
        text(2, 74, y + 2, it.name, it.enabled ? kBlack : kOffShadow);
        text(2, 72, y, it.name, !it.enabled ? kOff : on ? kOrange : kWhite);
        if (it.value.empty()) continue;
        text(2, 362, y + 2, it.value, kBlack);
        text(2, 360, y, it.value, on ? kOrange : kWhite);
    }
    quiet(note, 14, 3240, 0x59);
}

void Menus::message(const std::string& label, const std::string& s) {
    if (!ready()) return;
    backdrop();
    header(label);
    side(Centre);
    const float x = 320 - art_.width(6, s.c_str()) / 2;
    text(6, x + 2, 218, s, kBlack);
    text(6, x, 216, s, kWhite);
}

// ---- Time Attack's SELECT COURSE, in the original's order of calls ----

uint32_t Menus::less(uint32_t colour, int by) const {
    by = int8_t(by);
    if (by == 0) return colour;
    const int a = int(colour & 255);
    return (colour & 0xffffff00) | uint32_t(a < by ? 0 : (a - by) & 255);
}

std::string Menus::word(uint32_t address) const {
    const uint8_t* p = words_ ? words_->table(address) : nullptr;
    std::string w;
    for (; p && *p && w.size() < 128; ++p) w += char(*p);
    return w;
}

std::string Menus::courseName(int course) const {
    std::string w;
    for (const uint8_t* p = courseTable_ + 36 * course; *p && w.size() < 18; ++p) w += char(*p);
    return w;
}

// As the original's records begin (F_279ed8): five to each course, its names in turn, each
// 2 (a lap) or 4 seconds (the race) behind the one before. In each of the first two classes
// four courses' first are a rival's, the four names after the first five. The player's own
// go in their place.
void Menus::ranking(const Courses& c, int course, Rank* lap, Rank* total) const {
    static const int kRivals[2][4] = {{3, 0, 2, 1}, {4, 1, 5, 0}};
    auto name = [&](int i) {
        std::string w;
        for (const uint8_t* p = words_->table(kRecordNames + uint32_t(9 * i)); *p && w.size() < 8; ++p) w += char(*p);
        return w;
    };
    const uint32_t at = uint32_t(c.recordClass * 56 + course * 4);
    for (int i = 0; i < 5; ++i) {
        lap[i] = {name(i), int(u32(words_->table(kLapRecords + at))) + 2000 * i};
        total[i] = {name(i), int(u32(words_->table(kTotalRecords + at))) + 4000 * i};
    }
    for (int j = 0; c.recordClass < 2 && j < 4; ++j)
        if (kRivals[c.recordClass][j] == course) lap[0].name = total[0].name = name(5 + j);
    auto place = [&](Rank* r, int ms) {
        if (ms < 0) return;
        int i = 0;
        while (i < 5 && r[i].ms <= ms) ++i;
        if (i == 5) return;
        for (int k = 4; k > i; --k) r[k] = r[k - 1];
        r[i] = {c.player, ms};
    };
    place(lap, c.lap);
    place(total, c.total);
}

// F_277cd8: the arrows of the information's pages, then the four pages, each fading in or
// out with its own count while it is the page or was.
void Menus::courseInfo(const Courses& c, int course) {
    static const int kRivals[2][4] = {{3, 0, 2, 1}, {4, 1, 5, 0}};
    const uint8_t* table = courseTable_ + 36 * (course % 7);
    const int length = int(int16_t(u16(table + 22)));
    const uint32_t white = colour(251), rule = colour(243);
    if (c.freeRun) {
        // F_2791b8: Free Run shows only the lap length.
        text(7, 265, 202, fill(word(kLapLength), {double(length / 1000), double(length % 1000)}), white);
        return;
    }
    Rank lap[5], total[5];
    ranking(c, course, lap, total);
    bool rival = false;
    for (int j = 0; c.recordClass < 2 && j < 4; ++j) rival |= kRivals[c.recordClass][j] == course;
    for (int i = 0; i < 2; ++i) {
        sprite(58 + i, float(268 + 261 * i), 294, white);
        sprite(57, float(262 + 261 * i), 288, white);
        line(275, float(288 + 22 * i), 536, float(288 + 22 * i), rule, rule);
    }
    text(5, 330, 294, word(kSelectInfo), white);
    auto time = [&](int ms) { return fill(word(kTime), {double(ms / 1000 / 60), double(ms / 1000 % 60), double(ms % 1000)}); };
    auto speed = [&](int metres, float per, int ms) { return fill(word(kSpeed), {double(float(metres) * per / float(ms))}); };
    auto centred = [&](float y, const std::string& name, uint32_t colour) { text(6, float(316 - width(6, name) / 2), y, name, colour); };
    for (int p = 0; p < 4; ++p) {
        if (c.page != p && c.pageWas != p) continue;
        const int by = c.page == p ? int(127.f - ease(c.pageCount, 18, 127)) : int(ease(c.pageCount, 18, 127));
        const uint32_t green = less(colour(252), by), orange = less(colour(248), by), w = less(white, by), red = less(colour(250), by);
        if (p == 0) {
            text(6, 297, 152, fill(word(kLapLength), {double(length / 1000), double(length % 1000)}), green);
            text(6, 361, 170, word(kLaps), green);
            if (rival) sprite(70, 600, 216, red);
            text(5, 209, 198, word(kTotalRecord), orange);
            text(6, 222, 216, total[0].name, w);
            text(6, 367, 216, time(total[0].ms), w);
            text(6, 467, 216, speed(length, 10800, total[0].ms), w);
            text(5, 223, 238, word(kLapRecord), orange);
            text(6, 222, 258, lap[0].name, w);
            text(6, 367, 258, time(lap[0].ms), w);
            text(6, 467, 258, speed(length, 3600, lap[0].ms), w);
        } else if (p < 3) {
            const Rank* r = p == 1 ? total : lap;
            text(6, 204, 164, word(kRankings[p - 1]), orange);
            if (p == 1 && rival) sprite(70, 612, 196, red);
            for (int i = 0; i < 5; ++i) {
                const float y = float(196 + 16 * i);
                text(6, 225, y, fill(word(kPlace), {double(i + 1)}), w);
                centred(y, r[i].name, w);
                text(6, 390, y, time(r[i].ms), w);
                text(6, 478, y, speed(length, p == 1 ? 10800 : 3600, r[i].ms), w);
            }
        } else {
            text(6, 204, 164, word(kRankings[2]), orange);
            text(6, 225, 196, word(kFirstPlace), w);
            centred(196, lap[0].name, w);
            text(6, 390, 196, time(lap[0].ms), w);
            text(6, 478, 196, speed(length, 3600, lap[0].ms), w);
            for (int i = 0; i < 3; ++i) {
                const float y = float(230 + 16 * i);
                text(6, 243, y, fill(word(kSector), {double(i + 1)}), w);
                text(6, 346, y, time(c.sectors[i]), w);
                text(6, 440, y, speed(int(int16_t(u16(table + 24 + 2 * i))), 3600, c.sectors[i]), w);
            }
        }
    }
}

void Menus::pill(int body, int cap, int half, float y, float left, uint32_t colour) {
    sprite(body, left + float(100 - half), y, colour, float(2 * half + 12));
    sprite(cap, left + float(half + 112), y, colour);
}

// F_2765e8: one of the list's seven rows; the middle one is the course chosen. When the
// choice moves the rows slide a row's height, a name narrowing into a dot at one end and a
// dot widening into a name at the other.
void Menus::courseRow(const Courses& c, int row, int course, float left) {
    const int n = int(c.list.size()), t = c.count;
    const std::string name = courseName(course % 7);
    const int half = width(6, name) / 2;
    const float x = left + float(112 - half);
    const bool down = c.at - 1 == c.was || c.at + n - 1 == c.was, up = c.at + 1 == c.was || c.at - (n - 1) == c.was;
    const int s = down ? 28 - int(ease(t, 18, 28)) : int(ease(t, 18, 28)) - 28;
    const uint32_t white = colour(251);
    switch (row) {
    case 0:
        if (down) {
            pill(83, 87, half - int(ease(t - 6, 12, float(half))), float(s + 116), left, less(white, int(127.f - ease(t, 6, 127))));
            text(6, x, float(s + 120), name, less(white, int(ease(t - 6, 1, 127))));
            pill(83, 87, 0, float(s + 88), left, less(white, int(ease(t, 18, 127))));
        } else {
            pill(83, 87, 0, float(s + 116), left, less(white, int(127.f - ease(t, 18, 127))));
        }
        break;
    case 1:
    case 4: {
        const bool moving = row == 1 ? up : down;
        const int y = 28 * (row - 1);
        if (moving) {
            pill(83, 87, int(ease(t, 6, float(half))), float(y + s + 144), left, less(white, int(ease(t - 6, 12, 127))));
            text(6, x, float(y + s + 148), name, less(white, int(127.f - ease(t - 6, 12, 127))));
        } else {
            text(6, x, float(y + s + 148), name, white);
        }
        break;
    }
    case 2:
        pill(82, 86, int(ease(t, 18, float(half))), float(s + 172), left, less(white, int(127.f - ease(t, 18, 127))));
        pill(82, 86, half - int(ease(t, 18, float(half))), float((up ? 200 : 144) + s), left, less(white, int(ease(t, 18, 127))));
        text(6, x, float(s + 176), name, colour(248));
        if (course % 14 >= 7) sprite(93, left + 112, float(s + 176), colour(250));
        break;
    case 3:
        text(6, x, float(s + 204), name, white);
        break;
    case 5:
        if (up) {
            pill(83, 87, half - int(ease(t - 12, 6, float(half))), float(s + 256), left, less(white, int(127.f - ease(t, 12, 127))));
            text(6, x, float(s + 260), name, less(white, int(ease(t - 6, 1, 127))));
        } else {
            pill(83, 87, 0, float(s + 256), left, white);
        }
        break;
    case 6:
        if (down) {
            pill(83, 87, 0, float(s + 288), left, less(white, int(127.f - ease(t, 18, 127))));
        } else {
            pill(83, 87, 0, float(s + 288), left, white);
            pill(83, 87, 0, float(s + 316), left, less(white, int(ease(t, 18, 127))));
        }
        break;
    }
}

// F_25a4f0: black around an ellipse, darkening into it to three fifths of the way in, then
// a little over the rest; in 24 steps. On a wider screen its outside reaches further when
// it must to cover the corners.
void Menus::vignette(int rx, int ry, int cx, int cy) {
    newCall();
    float ox = 640, oy = 448, reach = 1;
    for (float x : {screenLeft(), screenRight()})
        for (float y : {0.f, 448.f}) {
            const float dx = (x - float(cx)) / ox, dy = (y - float(cy)) / oy;
            reach = std::max(reach, std::sqrt(dx * dx + dy * dy) / 0.98f);
        }
    ox *= reach, oy *= reach;
    auto at = [&](int i, float sx, float sy, bool fifths, float* p) {
        const float a = float(i % 24) * 0.0174532924f * 15;
        p[0] = float(cx + int(fifths ? std::cos(a) * sx * 3 / 5 : std::cos(a) * sx));
        p[1] = float(cy + int(fifths ? std::sin(a) * sy * 3 / 5 : std::sin(a) * sy));
    };
    const uint32_t black = 0x00000080, soft = 0x00000028;
    for (int i = 0; i < 24; ++i) {
        float p[12];
        at(i, ox, oy, false, p), at(i, float(rx), float(ry), false, p + 2), at(i + 1, ox, oy, false, p + 4), at(i + 1, float(rx), float(ry), false, p + 6);
        const uint32_t all[3] = {black, black, black};
        triangle(p, all);
        triangle(p + 2, all);
    }
    for (int i = 0; i < 24; ++i) {
        float p[8];
        at(i, float(rx), float(ry), false, p), at(i, float(rx), float(ry), true, p + 2), at(i + 1, float(rx), float(ry), false, p + 4), at(i + 1, float(rx), float(ry), true, p + 6);
        const uint32_t a[3] = {black, soft, black}, b[3] = {soft, black, soft};
        triangle(p, a);
        triangle(p + 2, b);
    }
    for (int i = 0; i < 24; ++i) {
        float p[6] = {float(cx), float(cy)};
        at(i, float(rx), float(ry), true, p + 2), at(i + 1, float(rx), float(ry), true, p + 4);
        const uint32_t all[3] = {soft, soft, soft};
        triangle(p, all);
    }
}

bool Menus::slotted(int course) {
    for (int s = 0; s < 2; ++s)
        if (slot_[s] == course) { slotUsed_[s] = ++slotClock_; return true; }
    const int s = slotUsed_[0] <= slotUsed_[1] ? 0 : 1;
    slot_[s] = -1;
    const int y = s * kSlotHeight;
    std::fill(coursePage_.px.begin() + std::ptrdiff_t(y) * kCoursePage, coursePage_.px.begin() + std::ptrdiff_t(y + kSlotHeight) * kCoursePage, 0u);
    auto copy = [&](int part, int id, int x, int to) {
        const uint8_t* p = sprites_ + 24 * id;
        auto at = [&](int k) { return int(int16_t(u16(p + 8 + 2 * k))); };
        return MenuArt::copyPart(coursePictures_, part, u64(p), at(2), at(3), at(4), at(5), coursePage_, x, to);
    };
    const bool ok = copy(14 + course, kViewSprite, 0, y) && copy(7 + course, kPlanSprite + course, 448, y) && copy(course, kNameSprite, 0, y + 304);
    r_.updateHudPage(Renderer::kMenuCourse, coursePage_);
    if (!ok) return false;
    slot_[s] = course;
    slotUsed_[s] = ++slotClock_;
    return true;
}

bool Menus::slottedTime(int time) {
    const int key = 7 + time;
    for (int s = 0; s < 2; ++s)
        if (slot_[s] == key) { slotUsed_[s] = ++slotClock_; return true; }
    const int s = slotUsed_[0] <= slotUsed_[1] ? 0 : 1;
    slot_[s] = -1;
    const int y = s * kSlotHeight;
    std::fill(coursePage_.px.begin() + std::ptrdiff_t(y) * kCoursePage, coursePage_.px.begin() + std::ptrdiff_t(y + kSlotHeight) * kCoursePage, 0u);
    const uint8_t* p = sprites_ + 24 * kTodSprite;
    auto at = [&](int k) { return int(int16_t(u16(p + 8 + 2 * k))); };
    const bool ok = MenuArt::copyPart(coursePictures_, 21 + time, u64(p), at(2), at(3), at(4), at(5), coursePage_, 0, y);
    r_.updateHudPage(Renderer::kMenuCourse, coursePage_);
    if (!ok) return false;
    slot_[s] = key;
    slotUsed_[s] = ++slotClock_;
    return true;
}

void Menus::slotSprite(int id, int course, float x, float y, uint32_t colour) {
    const int s = slot_[0] == course ? 0 : slot_[1] == course ? 1 : -1;
    if (s < 0) return;
    const uint8_t* p = sprites_ + 24 * id;
    auto at = [&](int k) { return float(int16_t(u16(p + 8 + 2 * k))); };
    const float u = id == kPlanSprite + course ? 448 : 0, v = float(s * kSlotHeight + (id == kNameSprite ? 304 : 0));
    newCall();
    quad(Renderer::kMenuCourse, x + at(0) - 1, y + at(1) - 1, at(4), at(5), u, v, at(4), at(5), kCoursePage, kCoursePage, colour);
}

// F_277390: behind the list, the course's plan over its view, lined and darkened over the
// tiles; the course before fading out under it.
void Menus::coursePictures(const Courses& c) {
    const int at = c.list[size_t(c.at)] % 7, was = c.list[size_t(c.was)] % 7;
    const float left = screenLeft(), right = screenRight();
    vignette(246, 168, 419, 206);
    const uint32_t lines = colour(128);
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), lines, lines);
    auto shown = [](float a) { return 0x80808000u | uint32_t(int(a)); };
    if (int(ease(c.count, 20, 51))) slotSprite(kPlanSprite + at, at, 224, 70, shown(ease(c.count, 20, 51)));
    if (int(51.f - ease(c.count, 20, 51))) slotSprite(kPlanSprite + was, was, 224, 70, shown(51.f - ease(c.count, 20, 51)));
    if (int(ease(c.count, 20, 80))) slotSprite(kViewSprite, at, 0, 0, shown(ease(c.count, 20, 80)));
    if (int(80.f - ease(c.count, 20, 80))) slotSprite(kViewSprite, was, 0, 0, shown(80.f - ease(c.count, 20, 80)));
    rect(left, 0, right - left, 448, colour(129));
    tiles(c.frame);
}

// F_279800's black first, then the information (F_277cd8), then the rest (F_277890). The list
// and the words above it keep their distance from the left side of a wider screen; the rest
// stays in the middle, and what is behind reaches out to the sides.
void Menus::courses(const Courses& c) {
    if (!ready() || c.list.empty()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const int n = int(c.list.size()), at = c.list[size_t(c.at)], was = c.list[size_t(c.was)];
    slotted(was % 7);
    slotted(at % 7);
    hold();
    if (c.fade > 0) rect(left, 0, right - left, 448, uint32_t(c.fade));
    courseInfo(c, at);
    const uint32_t white = colour(251), rule = colour(243);
    line(200, 98, 600, 98, rule, rule);
    line(200, 136, 600, 136, rule, rule);
    slotSprite(kNameSprite, at % 7, 208, 107, less(white, int(127.f - ease(c.count, 18, 127))));
    slotSprite(kNameSprite, was % 7, 208, 107, less(white, int(ease(c.count, 18, 127))));
    if (at >= 7) sprite(94, 500, 139, less(colour(250), int(127.f - ease(c.count, 18, 127))));
    if (was >= 7) sprite(94, 500, 139, less(colour(250), int(ease(c.count, 18, 127))));
    text(0, left + 10, 70, word(kSelectCourse), white);
    // F_2772a8: a band of black down the list, fading out and back in.
    newCall();
    const float band[12] = {left, 84, left + 190, 84, left, 182, left + 190, 182, left, 490, left + 190, 490};
    const uint32_t shade[6] = {0x50, 0x50, 0, 0, 0xa0, 0xa0};
    triangle(band, shade);
    triangle(band + 2, shade + 1);
    triangle(band + 4, shade + 2);
    triangle(band + 6, shade + 3);
    for (int row = 0; row < 7; ++row) courseRow(c, row, c.list[size_t((row + c.at + n - 2) % n)], left);
    coursePictures(c);
    release();
}


// ---- SELECT GRAND PRIX, in the original's order of calls ----

std::string Menus::gpName(int k, int difficulty) const {
    const int at = 5 * std::clamp(difficulty, 0, 2) + k;
    if (at < 0 || at > 15) return {};
    return word(u32(words_->table(kGpNames + uint32_t(4 * at))));
}

// F_276548: words in a colour of the table, its alpha `by` lower than it is now.
void Menus::say(int font, float x, float y, const std::string& s, int c, int by) { text(font, x, y, s, less(colour(c), by)); }

// F_24c688: one of a sprite's rows (and columns), squeezed to `height` 64ths of its own about
// `y`, from one row more of the texture than it has. It is placed as given, not a row and a
// column before.
void Menus::squeezed(int id, float x, float y, int column, int row, int height, uint32_t c) {
    const MenuArt::Sprite& s = art_.sprite(id);
    const int half = s.h * height / 64 / 2;
    newCall();
    if (half <= 0) return;
    quad(x + float(s.x), y + float(s.y - half), float(s.w), float(2 * half), float(s.u + column * s.w), float(s.v + row * s.h), float(s.w),
         float(s.h + 1), c);
}

// F_262140: ten boxes in two rows, filled under and outlined over, each with its shadow; the
// outline and its shadow are one call, the shadow first.
void Menus::boxes(uint32_t c243, uint32_t c246) {
    for (int k = 0; k < 10; ++k) {
        const float x = float(200 + 24 * k);
        rect(x, 260, 18, 16, c243);
        rect(x + 2, 262, 18, 16, c246);
        auto outline = [&](float d, uint32_t c) {
            line(x + d, 234 + d, x + 18 + d, 234 + d, c, c);
            line(x + 18 + d, 234 + d, x + 18 + d, 250 + d, c, c);
            line(x + 18 + d, 250 + d, x + d, 250 + d, c, c);
            line(x + d, 250 + d, x + d, 234 + d, c, c);
        };
        outline(0, c243);
        outline(2, c246);
    }
}

// F_262248: a band of shade at the top, the lines, the GP's mark, the blue and the tiles (all
// one of the four at a time), fading out over `t` frames from 0. They reach the sides of a
// wider screen; the mark stays in the middle.
void Menus::gpBackground(int mark, int t) {
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    rect(left, 0, wide, 86, uint32_t(f2i(96.f - ease(t, 60, 96))));
    const uint32_t lines = less(colour(128), f2i(ease(t, 60, 127)));
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), lines, lines);
    if (mark >= 0) sprite(108 + mark, 0, 110, 0x80808000u | uint32_t(f2i(19.f - ease(t, 60, 19))));
    rect(left, 0, wide, 448, less(colour(129), f2i(ease(t, 60, 127))));
    const uint32_t tile = 0x80808000u | uint32_t(f2i(127.f - ease(t, 45, 127)));
    const int k = 116 + (tiles_ / 2) % 4;
    for (int c = int(std::floor(left / 64)); c * 64 < right; ++c)
        for (int r = 0; r < 8; ++r) sprite(k, float(c * 64), float(r * 64), tile);
}

// The classes: the one chosen on a bar that widens as the choice moves; as one is taken, its
// name comes in large under "CLASS" while the rest goes.
void Menus::gpClasses(const GrandPrix& g) {
    const float left = screenLeft();
    const int c = g.count;
    if (g.classCount >= 0) {
        const int b = f2i(127.f - ease(g.classCount - 100, 60, 127));
        const std::string w = word(kClassWord);
        const int half = width(0, w) / 2;
        say(0, float(320 - half), 106, w, 251, b);
        say(0, float(322 - half), 108, w, 246, b);
        squeezed(32, 122, 145, 0, g.cls, 64, less(colour(251), b));
        squeezed(32, 124, 147, 0, g.cls, 64, less(colour(246), b));
    }
    say(0, left + 16, 67, word(kSelectGp), 251, f2i(127.f - ease(c, 60, 127)));
    const int fade = f2i(127.f - inAndOut(c, 60, 100, 160, 127));
    auto centred = [&](int font, float y, const std::string& s) {
        const int half = width(font, s) / 2;
        say(font, float(320 - half), y, s, 251, fade);
        say(font, float(322 - half), y + 2, s, 246, fade);
    };
    centred(0, 98, word(kSelectClass));
    centred(5, 122, word(kClassNotes[0]));
    centred(5, 132, word(kClassNotes[1]));
    const int lift = g.classes == 1 ? 16 : 0, moving = f2i(127.f - ease(g.moved, 18, 127));
    const uint32_t white = less(less(colour(251), moving), fade), shadow = less(less(colour(246), moving), fade);
    auto className = [&](int k) { return word(kClassNames + uint32_t(9 * k)); };
    const int half = f2i(ease(g.moved, 18, float(width(0, className(g.cls)) / 2)));
    const float y = float(lift + 32 * g.cls + 156);
    sprite(84, float(308 - half), y, white, float(2 * half + 14));
    sprite(84, float(310 - half), y + 2, shadow, float(2 * half + 14));
    sprite(88, float(half + 322), y, white);
    sprite(88, float(half + 324), y + 2, shadow);
    for (int k = 0; k <= g.classes; ++k) {
        const std::string s = className(k);
        const float x = float(320 - width(0, s) / 2), ty = float(lift + 160 + 32 * k);
        text(0, x, ty, s, less(colour(k == g.cls ? 248 : 251), fade));
        text(0, x + 2, ty + 2, s, less(colour(246), fade));
    }
    const int reach = f2i(ease(c, 30, 130));
    const uint32_t rule = less(colour(243), fade);
    line(float(320 - reach), 114, float(reach + 320), 114, rule, rule);
    gpBackground(0, 0);
}

// A class's GP on a coloured band, with its sponsors; EXTRA's four series turn on a wheel. Once
// it is taken a great ring shrinks away, a smaller one goes to the left and the rounds' dots
// come out of it, as the rest goes.
void Menus::gpCard(const GrandPrix& g) {
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    const int c = g.count;
    const uint32_t c243 = colour(243);
    if (c >= 300) {
        const float scale = 2.5f - ease(c - 300, 80, 2);
        ring(3, ease(c - 300, 100, 360) - 100 + 80, 192, scale, less(c243, f2i(127.f - inAndOut(c - 300, 16, 20, 100, 47))));
        // The original darkens the colour 96 for this one, which it does not draw with.
        if (scale <= 0.94f) ring(3, ease(c - 300, 100, -180) + 300, 192, 0.94f, c243);
    }
    for (int k = 0; k < 4 && (g.gp != 4 || k == 0); ++k)
        ring(0, ease(c - 340, 60, 180) + 50, float(k) * 52 + 110, 0.12f, less(c243, f2i(127.f - ease(c - 340, 60, 127))));
    const int fade = f2i(127.f - inAndOut(c - 160, 60, 140, 200, 127));
    const uint32_t rule = (c243 & 0xffffff00) | uint32_t(f2i(inAndOut(c - 160, 60, 140, 200, 127)));
    line(96, 290, 544, 290, rule, rule);
    const int s7 = f2i(ease(c - 300, 100, -180));
    const std::string gp = word(kGpWord);
    if (g.cls == 1) {
        const std::string name = gpName(g.series + 1, g.difficulty);
        const int half = width(2, name) / 2;
        const bool settled = c >= 220 && c < 300;
        if (settled && g.locked[g.series]) {
            sprite(219 + g.series, 180, 183, less(colour(251), f2i(127.f - ease(g.moved, 18, 32))));
            say(6, 284, 187, word(kUnavailable), 252, f2i(127.f - ease(g.moved, 18, 127)));
            say(2, float(s7 + 300 - half), 184, name, 251, f2i(127.f - ease(g.moved, 18, 12)));
            say(2, float(half + 300), 184, gp, 251, f2i(127.f - ease(g.moved, 18, 12)));
        } else if (settled) {
            sprite(219 + g.series, 180, 183, less(colour(251), f2i(127.f - ease(g.moved, 18, 127))));
            say(2, float(s7 + 300 - half), 184, name, 251, f2i(127.f - ease(g.moved, 18, 127)));
            say(2, float(half + 300), 184, gp, 251, f2i(127.f - ease(g.moved, 18, 127)));
        } else {
            sprite(219 + g.series, 180, 183, less(colour(251), fade));
            say(2, float(s7 + 300 - half), 184, name, 251, f2i(127.f - ease(c - 160, 60, 127)));
            say(2, float(half + 300), 184, gp, 251, fade);
        }
        // The other three under it, turning a place the way the choice moved; the one that came
        // in fades in, and the one chosen fades out from beside it.
        const float shift = float(f2i(ease(g.moved, 18, float(-g.dir * 20)))) - float(-g.dir * 20);
        auto item = [&](const std::string& s, int y, int b) {
            const int h = width(2, s) / 2;
            const float y0 = float(f2i(float(y) + shift)), y1 = float(f2i(float(y + 2) + shift));
            say(2, float(300 - h), y0, s, 251, b);
            say(2, float(302 - h), y1, s, 246, b);
            say(2, float(h + 300), y0, gp, 251, b);
            say(2, float(h + 302), y1, gp, 246, b);
        };
        for (int k = 1; k < 4; ++k) {
            const bool entering = settled && ((k == 1 && g.dir == -1) || (k == 3 && g.dir == 1));
            item(gpName((k + g.series) % 4 + 1, g.difficulty), 222 + 20 * (k - 1), entering ? f2i(127.f - ease(g.moved, 18, 127)) : fade);
        }
        if (settled) item(gpName(g.series + 1, g.difficulty), ((g.dir == -1 ? 4 : 0) - 1) * 20 + 222, f2i(ease(g.moved, 18, 127)));
    } else {
        const std::string name = gpName(g.cls == 2 ? 5 : 0, g.difficulty);
        const int half = width(2, name) / 2;
        say(2, float(s7 + 300 - half), 184, name, 251, f2i(127.f - ease(c - 160, 60, 127)));
        say(2, float(s7 + half + 300), 184, gp, 251, fade);
        const std::string one = word(kOneSeries);
        const int h = width(5, one) / 2;
        say(5, float(320 - h), 215, one, 243, fade);
        say(5, float(322 - h), 217, one, 246, fade);
        boxes(less(colour(243), fade), less(colour(246), fade));
    }
    // Its band and lines, drawn out across from either side.
    const uint32_t lines = (c243 & 0xffffff00) | uint32_t(f2i(inAndOut(c - 160, 60, 140, 200, 127)));
    const float reach = float(f2i(ease(c - 160, 60, 640))) * wide / 640;
    line(left, 176, left + reach, 176, lines, lines);
    line(left, 178, left + reach, 178, lines, lines);
    line(right, 206, right - reach, 206, lines, lines);
    line(right, 208, right - reach, 208, lines, lines);
    rect(left, 179, wide, 28, less(colour(113 + g.cls), f2i(127.f - inAndOut(c - 160, 60, 140, 200, 104))));
    const int going = f2i(ease(c - 300, 60, 127));
    say(0, left + 16, 67, word(kSelectGp), 251, going);
    say(0, left + 18, 69, word(kSelectGp), 246, going);
    const std::string w = word(kClassWord);
    const int ch = width(0, w) / 2;
    say(0, float(320 - ch), 106, w, 251, going);
    say(0, float(322 - ch), 108, w, 246, going);
    squeezed(32, 122, 145, 0, g.cls, 64, less(colour(251), going));
    squeezed(32, 124, 147, 0, g.cls, 64, less(colour(246), going));
    for (int i = 0; i < 3; ++i) {
        const std::string s = word(kSponsors[i]);
        const int h = width(5, s) / 2;
        say(5, float(320 - h), float(296 + 14 * i), s, 251, fade);
        say(5, float(322 - h), float(298 + 14 * i), s, 246, fade);
    }
    gpBackground(0, c - 300);
}

// The rounds: their dots and names come in, then gather on the first, and each round's course,
// its pictures and figures, is shown in turn for 500 frames. Once taken, it goes dark under the
// ring and the name, which go to the middle.
void Menus::gpRounds(const GrandPrix& g) {
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    const int c = g.count, rounds = g.gp == 4 ? 1 : 4;
    const uint32_t c243 = colour(243);
    ring(3, ease(g.out, 60, 200) + 120, 192, 0.94f, c243);
    const std::string name = gpName(g.gp, g.difficulty);
    say(2, float(f2i(ease(g.out, 60, 200)) + 120 - width(2, name) / 2), 184, name, 251, 0);
    if (g.out > 0) rect(left, 0, wide, 448, uint32_t(f2i(ease(g.out, 60, 127))));  // F_25a178
    for (int k = 0; k < rounds; ++k) {
        uint32_t dot = c243;
        float drop = 0;
        if (k > 0) {
            dot = less(c243, f2i(ease(c - 480, 40, 127)));
            drop = ease(c - 480, 40, float(-40 * k));
        }
        ring(0, 230, float(k) * 52 + 110 + drop, 0.12f, dot);
    }
    // "Round" and its number, in letters of one sprite, each a step of its width along.
    const uint8_t* steps = words_->table(kRoundSteps);
    for (int k = 0; k < rounds; ++k) {
        int b, top = 52 * k;
        if (g.gp != 4 && c >= 500) {
            const int p = roundPhase(c, k);
            top = 0;
            b = p >= 1541 ? f2i(127.f - ease(p - 1540, 80, 127)) : p < 80 ? f2i(127.f - ease(80 - p, 80, 127)) : 127;
        } else if (c < 460 || k == 0) {
            b = f2i(127.f - ease(c - 400, 30, 127));
        } else {
            b = f2i(ease(c - (5 * (3 - k) + 460), 30, 127));
        }
        const uint32_t col = less(colour(251), b);
        int at = 0;
        for (int i = 0; i < 5; ++i) {
            sprite(30, float(at + 250), float(top + 96), col, -1, float(24 * i));
            at = (at + u16(steps + 2 * i)) & 0xffff;
        }
        sprite(30, float(at + 250), float(top + 96), col, -1, float(24 * (5 + k)));
    }
    auto course = [&](int k) { return int(u32(words_->table(kGpCourses + uint32_t(16 * g.gp + 4 * k)))) % 7; };
    if (c >= 520) {
        const int b = f2i(127.f - ease(c - 520, 80, 127));
        std::string cls;
        for (const uint8_t* p = words_->table(kGpClasses + uint32_t(9 * g.gp)); *p && cls.size() < 8; ++p) cls += char(*p);
        say(11, 250, 202, named(word(kClassLine), cls), 251, b);
        say(11, 250, 222, named(word(kRuleLine), word(u32(words_->table(kGpRules + uint32_t(4 * g.gp))))), 251, b);
        say(11, 250, 242, word(kEntryLine), 251, b);
    }
    if (c < 500) return;
    // Its course's name and figures. The oval's come at once 81 frames in.
    for (int k = 0; k < rounds; ++k) {
        const int s2 = g.gp == 4 ? (c + 1120 < 1701 ? 0 : 1700) : roundPhase(c, k);
        int s6 = 0;
        if (c < 580 || g.gp == 4) s6 = k == 0 ? f2i(ease(s2 - 1540, 80, 127)) : 0;
        else s6 = s2 >= 80 ? f2i(ease(s2 - 1540, 80, 127)) : f2i(ease(80 - s2, 80, 127));
        squeezed(31, 250, 136, 0, course(k), f2i(ease(s6, 64, 64)), less(colour(81), 127 - s6));
        const uint32_t grey = 0x80808000u | uint32_t(s6);
        const int length = int(int16_t(u16(courseTable_ + 36 * course(k) + 22)));
        text(6, 250, 144, fill(word(kLapLengthLine), {double(length / 1000), double(length % 1000)}), grey);
        text(6, 250, 160, fill(word(kLapLine), {double(int(u32(words_->table(kGpLaps + uint32_t(4 * g.gp)))))}), grey);
        text(6, 250, 176, fill(word(kQualifyLine), {double(int(u32(words_->table(kGpQualify + uint32_t(16 * g.gp + 4 * k)))))}), grey);
    }
    const uint32_t orange = 0xffb20000u | uint32_t(f2i(ease(c - 500, 80, 127)));
    line(240, 194, 620, 194, orange, orange);
    vignette(f2i(ease(c - 500, 80, 246)), f2i(ease(c - 500, 80, 168)), 419, 206);
    const uint32_t lines = colour(128);
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), lines, lines);
    // Its plan over its view, as SELECT COURSE has them; the oval's at once.
    for (int k = 0; k < rounds; ++k) {
        int s6 = 0;
        if (g.gp == 4) s6 = f2i(ease(1700 - 1540, 80, 90));
        else {
            const int p = roundPhase(c, k);
            s6 = p >= 1541 ? f2i(ease(p - 1540, 80, 80)) : p < 80 ? f2i(ease(80 - p, 80, 80)) : 0;
        }
        if (s6 == 0) continue;
        const uint32_t shown = 0x80808000u | uint32_t(s6);
        slotSprite(kPlanSprite + course(k), course(k), 224, 70, shown);
        slotSprite(kViewSprite, course(k), 0, 0, shown);
    }
}

// F_265800's black first, over all but the panel and the team; then F_262508. What is in the
// original's middle stays in the middle of a wider screen, its title keeps its distance from
// the left side, and the bands, lines and what is behind reach out to the sides.
void Menus::grandPrix(const GrandPrix& g, const Team& t) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    tiles_ = g.frame;
    // The rounds' pictures, two at a time; those of the rounds shown are made ready first.
    if (g.view == 4 && g.count >= 500)
        for (int k = 0; k < (g.gp == 4 ? 1 : 4); ++k) {
            const int p = roundPhase(g.count, k);
            if (g.gp == 4 || p >= 1541 || p < 80) slotted(int(u32(words_->table(kGpCourses + uint32_t(16 * g.gp + 4 * k)))) % 7);
        }
    hold();
    if (g.fade > 0) rect(left, 0, wide, 448, uint32_t(g.fade));
    if (g.view == 0) gpClasses(g);
    else if (g.view == 2) gpCard(g);
    else gpRounds(g);
    release();
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(g.guide);
    info(g.info, kGpMessages);
    team(t);
}

// ---- Time Attack's SELECT T.A. CLASS (F_280840) ----

void Menus::taClass(const TaClass& ta, const Team& t) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    tiles_ = ta.frame;
    hold();
    if (ta.fade > 0) rect(left, 0, wide, 448, uint32_t(ta.fade));
    say(0, left + 16, 67, word(kSelectTaClass), 251, f2i(127.f - ease(ta.count, 60, 127)));
    const int fade = f2i(127.f - inAndOut(ta.count, 60, 100, 160, 127));
    auto centred = [&](int font, float y, const std::string& s) {
        const int half = width(font, s) / 2;
        say(font, float(320 - half), y, s, 251, fade);
        say(font, float(322 - half), y + 2, s, 246, fade);
    };
    centred(0, 98, word(kTaSelectClass));
    centred(5, 120, word(kTaClassNotes[0]));
    centred(5, 132, word(kTaClassNotes[1]));
    centred(5, 144, word(kTaClassNotes[2]));
    const int lift = (3 - ta.classes) * 16;
    const int moving = f2i(127.f - ease(ta.moved, 18, 127));
    const uint32_t white = less(less(colour(251), moving), fade);
    auto className = [&](int k) { return word(kTaClassNames + uint32_t(9 * k)); };
    const int half = f2i(ease(ta.moved, 18, float(width(0, className(ta.cls)) / 2)));
    const float y = float(lift + 160 + 32 * ta.cls);
    sprite(84, float(308 - half), y, white, float(2 * half + 14));
    sprite(88, float(half + 322), y, white);
    for (int k = 0; k < ta.classes; ++k) {
        const std::string s = className(k);
        const float x = float(320 - width(0, s) / 2), ty = float(lift + 164 + 32 * k);
        text(0, x, ty, s, less(colour(k == ta.cls ? 248 : 251), fade));
        text(0, x + 2, ty + 2, s, less(colour(246), fade));
    }
    const int reach = f2i(ease(ta.count, 30, 130));
    const uint32_t rule = less(colour(243), fade);
    line(float(320 - reach), 114, float(reach + 320), 114, rule, rule);
    gpBackground(1, 0);
    release();
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(2);
    info(ta.info, kTaMessages);
    team(t);
}

// ---- Free Run's SELECT Time of Day (F_2792a0) ----

void Menus::timeOfDay(const TimeOfDay& tod, const Team& t) {
    if (!ready()) return;
    const uint8_t* row = courseTable_ + 36 * (tod.course % 7);
    const int timeCount = std::clamp(int(row[18]), 1, 3);
    int times[3] = {0, 1, 2};
    for (int k = 0; k < timeCount; ++k) times[k] = row[19 + k];
    const int curTime = times[std::clamp(tod.at, 0, timeCount - 1)];
    const int wasTime = times[std::clamp(tod.was, 0, timeCount - 1)];
    slottedTime(wasTime);
    slottedTime(curTime);

    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    hold();
    if (tod.fade > 0) rect(left, 0, wide, 448, uint32_t(tod.fade));
    text(1, 174, 86, word(kSelectTimeOfDay), colour(251));

    static constexpr int kSlotX[5] = {0, 86, 212, 338, 424};
    auto drawSlot = [&](int slotIdx, int tm) {
        const float bx = float(kSlotX[slotIdx]);
        int ringBy = 96, wordAlpha = 0x20;
        if (tm == curTime) {
            ringBy = f2i(96.f - ease(tod.count, 20, 96));
            wordAlpha = 0x20 + f2i(ease(tod.count, 20, 96));
        } else if (tm == wasTime) {
            ringBy = f2i(ease(tod.count, 20, 96));
            wordAlpha = 0x80 + f2i(ease(tod.count, 20, -96));
        }
        const uint32_t rc = less(colour(243), ringBy), rc2 = less(rc, 26);
        ring(3, bx + 107.f, 204.f, 1.0f, rc);
        ring(3, bx + 107.f, 204.f, 1.01f, rc2);
        ring(3, bx + 107.f, 204.f, 0.99f, rc2);
        sprite(kTodWordSprite + tm, bx + 28.f, 191.f, 0x80808000u | uint32_t(wordAlpha));
    };
    if (timeCount == 1) drawSlot(2, times[0]);
    else if (timeCount == 2) { drawSlot(1, times[0]); drawSlot(3, times[1]); }
    else { drawSlot(0, times[0]); drawSlot(2, times[1]); drawSlot(4, times[2]); }

    const uint32_t lines = colour(128);
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), lines, lines);
    auto drawPhoto = [&](int tm, int alpha) {
        if (alpha <= 0) return;
        const int s = slot_[0] == 7 + tm ? 0 : slot_[1] == 7 + tm ? 1 : -1;
        if (s < 0) return;
        newCall();
        across(Renderer::kMenuCourse, -1, -1, 640, 448, 0, float(s * kSlotHeight), kCoursePage, kCoursePage, 0x80808000u | uint32_t(alpha));
    };
    drawPhoto(curTime, f2i(ease(tod.count, 20, 80)));
    drawPhoto(wasTime, f2i(80.f - ease(tod.count, 20, 80)));
    release();

    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(1);
    info(tod.info, kFreeRunMessages);
    team(t);
}

// ---- Free Run's SELECT Car Class (F_280340) ----

void Menus::carClass(const CarClass& cc, const Team& t) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    hold();
    if (cc.fade > 0) rect(left, 0, wide, 448, uint32_t(cc.fade));
    text(7, 24, 76, word(kSelectCarClass), colour(251));
    auto className = [&](int k) { return word(kCarClassNames + uint32_t(12 * k)); };
    for (int k = 0; k < cc.classes; ++k) text(6, 46, float(106 + 32 * k), className(k), colour(k == cc.cls ? 248 : 251));
    sprite(95, 14, float(106 + 32 * cc.cls), colour(251));
    const uint32_t pillCol = less(colour(251), f2i(127.f - ease(cc.count, 18, 127)));
    const int w = f2i(ease(cc.count, 18, float(width(6, className(cc.cls)))));
    const float py = float(102 + 32 * cc.cls);
    sprite(82, 34, py, pillCol, float(w + 12));
    sprite(86, float(w + 46), py, pillCol);
    static constexpr int kCarX[3] = {50, 46, 29};
    const int inX = kCarX[cc.cls] + 640 + f2i(ease(cc.count, 20, -640));
    const int inA = f2i(ease(cc.count, 20, 127));
    if (inA > 0) sprite(kCarClassSprite + cc.cls, float(inX), 158, 0x80808000u | uint32_t(inA));
    const int outX = kCarX[cc.was] + f2i(ease(cc.count, 20, -640));
    const int outA = f2i(127.f - ease(cc.count, 20, 127));
    if (outA > 0) sprite(kCarClassSprite + cc.was, float(outX), 158, 0x80808000u | uint32_t(outA));
    const uint32_t lines = colour(128);
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), lines, lines);
    rect(left, 0, wide, 448, colour(129));
    tiles(cc.frame);
    release();

    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(2);
    info(cc.info, cc.part);
    team(t);
}

// ---- DUEL's SELECT DUEL (F_27fc00) ----

void Menus::duel(const DuelSelect& d, const Team& t) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    auto name = [&](int k) { return word(kDuelNames + uint32_t(16 * k)); };
    slotted(d.course[d.was]);
    slotted(d.course[d.at]);
    hold();
    if (d.fade > 0) rect(left, 0, right - left, 448, uint32_t(d.fade));
    const uint32_t rule = colour(243);
    line(200, 98, 600, 98, rule, rule);
    line(200, 136, 600, 136, rule, rule);
    // "VS" and the duel's name in large letters, the one before fading out under it.
    if (d.at != 4) vectorText(word(kVsWord), 242, 131, 0.5098f, colour(243));
    auto big = [&](int k, int by) {
        if (k == 4) vectorText(name(k), 217, 129, 0.7f, less(colour(243), by));
        else vectorText(name(k), 314, 131, 0.85f, less(colour(243), by));
    };
    big(d.at, f2i(127.f - ease(d.count, 18, 127)));
    big(d.was, f2i(ease(d.count, 18, 127)));
    text(0, 14, 70, word(kSelectDuel), colour(251));
    for (int k = 0; k < 5; ++k) text(6, 43, float(138 + 28 * k), name(k), colour(k == d.at ? 248 : 251));
    const float y = float(134 + 28 * d.at);
    sprite(95, 12, y + 2, colour(251));
    const uint32_t pillCol = less(colour(251), f2i(127.f - ease(d.count, 18, 127)));
    const int half = 2 * f2i(ease(d.count, 18, float(width(6, name(d.at)) / 2)));
    sprite(82, 32, y, pillCol, float(half + 12));
    sprite(86, float(half + 44), y, pillCol);
    text(6, 202, 164, word(kDuelInfoWord), colour(248));
    std::string course = word(kDuelCourseWord);  // "COURSE : %s"
    if (const size_t at = course.find("%s"); at != std::string::npos) course.replace(at, 2, courseName(d.course[d.at]));
    text(6, 298, 190, course, colour(251));
    text(6, 324, 208, word(kDuelLapsWord), colour(251));
    Courses c;
    c.list = {d.course[d.at], d.course[d.was]};
    c.at = 0;
    c.was = 1;
    c.count = d.count;
    c.frame = d.frame;
    coursePictures(c);
    release();

    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(2);
    info(d.info, kDuelMessages);
    team(t);
}

// ---- SELECT YOUR CAR (F_266ef0, F_268b88) ----

void Menus::carBoxes(const CarSelect& c, float rx) {
    const uint32_t white = colour(243), black = colour(246);
    const std::string dash = word(kDash);
    auto labelOf = [&](int entry) -> std::string {
        if (entry < 0) return dash;
        const uint8_t* row = words_->table(kCarEntries + uint32_t(entry) * 12);
        if (c.phase == 0) return word(kCarBodies + uint32_t(u16(row)) * 24);
        return word(kCarEngines + uint32_t(u16(row + 2)) * 46 + 1);
    };
    for (int s2 = 0; s2 < 2; ++s2) {
        const int target = s2 == 0 ? c.nextEntry : c.prevEntry;
        if (s2 == 1 && target >= 0) { newCall(); arrow(rx + 475, 48, 7, 2, white); }
        if (s2 == 0 && target >= 0) { newCall(); arrow(rx + 615, 28, 7, 3, white); }
        const std::string label = labelOf(target);
        text(5, rx + float(548 - width(5, label) / 2), float(s2 * 20 + 24), label, black);
        rect(rx + 482, float(s2 * 20 + 22), 128, 14, white);
        rect(rx + float(480 - s2 * 20), float(s2 * 20 + 20), 152, 18, black);
    }
}

void Menus::carSelect(const CarSelect& c) {
    if (!ready()) return;
    const uint8_t* entries = words_->table(kCarEntries);
    const uint8_t* bodies = words_->table(kCarBodies);
    const uint8_t* engines = words_->table(kCarEngines);
    if (!entries || !bodies || !engines) return;
    const uint8_t* ent = entries + uint32_t(c.entry) * 12;
    const int body = int(u16(ent)), engine = int(u16(ent + 2));
    const uint8_t* bro = bodies + uint32_t(body) * 24;
    const uint8_t* ero = engines + uint32_t(engine) * 46;
    const int maker = int(int8_t(c.phase == 0 ? bro[11] : ero[11]));
    const std::string carName = word(kCarBodies + uint32_t(body) * 24);
    const std::string engName = word(kCarEngines + uint32_t(engine) * 46 + 1);
    const int tier = engine < 6 ? 0 : engine < 12 ? 1 : engine < 18 ? 2 : 3;
    const int transType = int(int8_t(ero[36]));
    const int gears = int(u32(words_->table(kGearCounts + uint32_t(transType) * 4)));

    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    const float lx = left, rx = right - 640;

    hold();
    if (!c.fadePanel && c.fade > 0) rect(left, 0, wide, 448, uint32_t(c.fade));
    if (c.phase < 3) {
        if (c.count < 270) {
            const int by = c.count < 32 ? 127 - (c.count << 2) : c.count < 239 ? 0 : std::min(127, (c.count - 239) << 2);
            const std::string title = word(kSelectCar);
            const float half = vectorWidth(title, 0.7231f) * 0.5f;
            vectorText(title, 334.f - half, 204, 0.7231f, less(colour(243), by));
        }
        if (c.count >= 270) {
            const int uiBy = c.count < 334 ? std::max(0, 127 - ((c.count - 270) << 1)) : 0;
            const int nameBy = f2i(127.f - ease(c.count - 270, 64, 127));
            const uint32_t s6 = less(colour(251), uiBy);
            sprite(17 + maker, lx - 10, 6, s6);
            sprite(29, lx, 0, s6);
            line(lx + 180, 56, lx + 320, 56, colour(136), colour(137));
            line(lx + 320, 56, lx + 500, 56, colour(137), 0);
            if (c.phase == 0) {
                vectorText(carName, lx + 200, 50, 0.6336f, less(colour(243), nameBy));
                text(5, lx + 180, 60, fill(word(kCarLen), {double(int16_t(u16(bro + 16)))}), s6);
                text(5, lx + 189, 70, fill(word(kCarWidth), {double(int16_t(u16(bro + 18)))}), s6);
                text(5, lx + 194, 80, fill(word(kCarTrans), {double(gears)}), s6);
                text(5, lx + 233, 90, fill(word(kCarSpeed), {double(int16_t(u16(ero + 40)))}), s6);
                for (int i = 0; i < 3; ++i)
                    rect(lx + 120, float(300 + 12 * i), float(int8_t(ero[42 + i]) * 10), 6, colour(84 + i));
                if (c.numItems >= 2) carBoxes(c, rx);
            } else {
                vectorText(engName, lx + 200, 50, 0.6336f, less(colour(243), nameBy));
                for (int i = 0; i < 3; ++i)
                    rect(lx + 120, float(300 + 12 * i), float(int8_t(ero[42 + i]) * 10), 6, colour(84 + i));
                if (tier < 3) text(7, lx + 180, 60, word(kEngineNames[tier]), colour(252));
                if (c.numEngines >= 2) carBoxes(c, rx);
            }
            if (c.phase == 2) {
                sprite(110, 389, float(112 + (c.manual ? 68 : 0)), colour(251));
                const uint32_t atCol = less(colour(!c.manual ? 240 : 251), f2i(ease(c.transAnim, 16, 80)));
                const uint32_t mtCol = less(colour(c.manual ? 240 : 251), f2i(ease(16 - c.transAnim, 16, 80)));
                vectorText(word(kAtWord), 434, 167, 1.25f, atCol);
                vectorText(word(kMtWord), 435, 233, 1.25f, mtCol);
            }
        }
    } else {
        // Phase 3: Confirmation (F_268b88).
        const float carW = vectorWidth(carName, 0.6336f);
        vectorText(carName, lx + 40, 63, 0.6336f, colour(243));
        vectorText(carName, lx + 42, 65, 0.6336f, colour(246));
        line(lx + 28, 65, lx + carW + 128, 65, colour(243), colour(246));
        auto shadowed = [&](int font, float x, float y, const std::string& s, int col) {
            say(font, x, y, s, col, 0);
            say(font, x + 2, y + 2, s, 246, 0);
        };
        if (body < 12 && (body & 1)) shadowed(1, lx + carW + 10, 70, word(kExtraTag), 252);
        shadowed(1, lx + 40, 78, word(kPlusWord), 251);
        say(1, lx + 32, 98, word(kEnginePrefix[tier]), 248, 0);
        shadowed(1, lx + 32, 98, word(kEngineNames[tier]), 251);
        shadowed(0, lx + 32, 134, word(kTransWord), 251);
        shadowed(0, lx + 222, 134, word(kTransNames + uint32_t((transType * 2 + (c.manual ? 1 : 0)) * 4)), 250);
        sprite(110, rx + 435, 71, colour(251));
        vectorText(word(kOkWord), rx + 480, 126, 1.25f, colour(240));
    }
    if (c.sceneFade > 0) rect(left, 0, wide, 448, uint32_t(c.sceneFade));
    release();

    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(c.guide);
    info(c.info, kCarMessages);
    if (c.fadePanel && c.fade > 0) rect(left, 0, wide, 448, uint32_t(c.fade));
}

// The table's rows: the GPs', the duels' from 6, the classes' from 11, a free run's 14, a 99
// Trial's 15, Pac-Man's 16, VS 17.
std::string Menus::raceSubtitle(int mode, int gp, int duel, int taClass) const {
    if (!words_) return {};
    const int row = mode == 0 ? std::min(5, std::max(0, gp)) : mode == 1 ? 6 + std::min(4, std::max(0, duel))
                  : mode == 2 ? (11 + std::min(2, std::max(0, taClass))) : mode == 4 ? 15 : mode == 5 ? 16 : mode == 6 ? 17 : 14;
    return word(u32(words_->table(kIntroSubtitles + uint32_t(row) * 4)));
}

void Menus::setIntroLogo(const Page& logo) {
    if (logo.w > 0 && logo.h > 0 && !logo.px.empty()) r_.setHudPage(Renderer::kMenuLogo, logo);
}

int Menus::bgmRowForTrack(const Disc& disc, int trackNo) {
    const uint8_t* tbl = disc.table(kBgmTracks);
    if (!tbl) return -1;
    for (int i = 0; i < 20; ++i) {
        const int32_t v = int32_t(u32(tbl + size_t(i) * 248));
        if (v == trackNo) return i + 1;
    }
    return -1;
}

std::string Menus::songLabel(int bgm) const {
    if (!words_) return "";
    if (bgm <= 0) return word(kBgmMute);
    if (bgm == 1) return word(kRandomPlay);
    const int trackNo = bgm - 1;
    const int row = bgmRowForTrack(*words_, trackNo);
    const std::string title = row >= 0 ? words_->text(kBgmNames + uint32_t(row) * 248) : "";
    char b[256];
    const std::string fmt = word(kBgmFormat);
    std::snprintf(b, sizeof b, fmt.empty() ? "%02d. %s" : fmt.c_str(), trackNo, title.c_str());
    return b;
}

void Menus::stripsRotX(int g, float xCenter, float gx, float gy, float gscale, float rotRad, uint32_t c243) {
    size_t from = 0, size = 0;
    if (!part(introFont_, uint32_t(g), from, size) || size < 4) return;
    const uint8_t* e = &introFont_[from];
    const int count = u16(e);
    size_t at = 4;
    const uint32_t cs[3] = {c243, c243, c243};
    const float cr = std::cos(rotRad), sr = std::sin(rotRad);
    newCall();
    for (int k = 0; k < count && at + 4 <= size; ++k) {
        const uint32_t n = u32(e + at);
        at += 4;
        if (n > (size - at) / 8) break;
        std::vector<float> p(size_t(n) * 2);
        for (uint32_t i = 0; i < n; ++i) {
            const float lx = float(s16(e + at + size_t(i) * 8)) / 16.f * gscale;
            const float ly = float(s16(e + at + size_t(i) * 8 + 2)) / 16.f * gscale * 0.92f;
            const float ry = ly * cr;
            const float rz = -ly * sr;
            const float persp = 512.f / (772.f + rz);
            p[size_t(i) * 2] = xCenter + gx + lx * persp;
            p[size_t(i) * 2 + 1] = gy + ry * persp;
        }
        for (uint32_t i = 2; i < n; ++i) {
            const float t[6] = {p[(size_t(i) - 2) * 2], p[(size_t(i) - 2) * 2 + 1], p[(size_t(i) - 1) * 2],
                                p[(size_t(i) - 1) * 2 + 1], p[size_t(i) * 2], p[size_t(i) * 2 + 1]};
            triangle(t, cs);
        }
        at += size_t(n) * 8;
    }
}

void Menus::introVectorWord(int entryIdx, float xCenter, float rotRad, uint32_t c243) {
    if (entryIdx < 0 || entryIdx >= 11 || size_t(entryIdx + 1) * 256 > introPos_.size()) return;
    const std::string s = entryIdx < 7 ? courseName(entryIdx) : word(u32(words_->table(kIntroRounds + uint32_t(entryIdx - 7) * 4)));
    for (size_t i = 0; i < s.size() && i < 16; ++i) {
        if (uint8_t(s[i]) <= 32) continue;
        const uint8_t* p = &introPos_[size_t(entryIdx) * 256 + i * 16];
        const float gx = f32(p), gy = f32(p + 4), gscale = f32(p + 8);
        stripsRotX(int(uint8_t(s[i])) - 33, xCenter, gx, gy, gscale, rotRad, c243);
    }
}

void Menus::courseIntro(const CourseIntro& c) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    const int f = c.frame;

    hold();
    if (c.fade > 0) rect(left, 0, wide, 448, uint32_t(c.fade));

    // Horizontal rule that grows left-to-right and rises with logo (F_265c50 lines 59-82).
    const int rise = f2i(ease(f - 240, 120, -160));
    if (f > 0) {
        const float y = float(210 + rise);
        const float x1 = float(f < 180 ? 50 + f * 3 : 590);
        const int lv = std::max(0, 127 - f2i(inAndOut(f, 100, 240, 320, 120)));
        const uint32_t cLine = (uint32_t(lv) * 0x01010100u) | 0x80u;
        line(50, y, x1, y, cLine, cLine);
    }

    // Mode / GP logo (sprite 271 via kMenuLogo) + subtitle (F_265c50 lines 84-192).
    if (c.hasLogo) {
        const int a = f2i(ease(f - 120, 80, 127));
        if (a > 0) {
            const int rgb = f2i(ease(f - 240, 80, 120));
            const uint32_t col = (uint32_t(rgb) * 0x01010100u) | uint32_t(a);
            newCall();
            quad(Renderer::kMenuLogo, 120.f, float(184 + rise), 396.f, 24.f, 0.f, 0.f, 396.f, 24.f, 396.f, 24.f, col);
        }
    }
    {
        const int a = f2i(ease(f - 140, 80, 127));
        if (a > 0) {
            const int rgb = f2i(ease(f - 240, 80, 120));
            const uint32_t col = (uint32_t(rgb) * 0x01010100u) | uint32_t(a);
            const std::string sub = raceSubtitle(c.mode, c.gp, c.duel, c.taClass);
            text(7, float(320 - width(7, sub) / 2), float(214 + rise), sub, col);
        }
    }

    // 3D rotating ROUND 1..4 (GP mode only, F_265c50 lines 200-248).
    if (c.mode == 0) {
        const int a = f2i(inAndOut(f - 300, 60, 80, 140, 127));
        if (a > 0) {
            const float deg = -90.f + ease(f - 300, 107, 90);
            const int roundIdx = std::min(3, std::max(0, c.round));
            introVectorWord(7 + roundIdx, 320.f, deg * kPi / 180.f, less(colour(243), 127 - a));
        }
    }

    // 3D rotating + triple-splitting course name (F_265c50 lines 249-326).
    {
        const int a = f2i(inAndOut(f - 400, 40, 80, 140, 127));
        if (a > 0) {
            const float deg = -90.f + inAndOut(f - 400, 40, 80, 140, 90);
            const uint32_t col = less(colour(243), 127 - a);
            for (int s3 = -1; s3 <= 1; ++s3) {
                if (s3 != 0 && f < 480) continue;
                const float xc = 320.f + float(s3 * 2 * (460 - f));
                introVectorWord(c.course % 7, xc, deg * kPi / 180.f, col);
            }
        }
    }

    // Black transition flash at frame 460..491 (F_265c50 lines 328-343).
    if (f >= 460 && f < 492) {
        const int a = std::max(0, 127 - f2i(ease(f - 460, 30, 127)));
        if (a > 0) rect(left, 0, wide, 448, uint32_t(a));
    }

    if (f >= 461) {
        // BGM selector bar (F_24e9c8).
        const int dir = (c.bgm == c.bgmWas - 1 || c.bgm == c.bgmWas + 15) ? 1 : -1;
        const int xc = dir == 1 ? f2i(ease(c.bgmCount, 12, 640)) - 320 : f2i(ease(c.bgmCount, 12, -640)) + 960;
        const std::string curLabel = songLabel(c.bgm);
        const int cw = width(6, curLabel);
        text(6, float(xc - cw / 2), 393.f, curLabel, less(colour(252), 127 - f2i(ease(c.bgmCount, 12, 127))));
        if (c.bgmCount < 30 && c.bgmWas != c.bgm) {
            const std::string wasLabel = songLabel(c.bgmWas);
            const int ww = width(6, wasLabel);
            text(6, float(xc + dir * 640 - ww / 2), 393.f, wasLabel, less(colour(252), f2i(ease(c.bgmCount, 30, 127))));
        }
        arrow(31.f, 400.f, 5.f, 2, colour(243));
        arrow(610.f, 400.f, 5.f, 3, colour(243));
        const int barH = f2i(ease(c.bgmBarFrame, 30, 28));
        if (barH > 0) rect(left, 386.f, wide, float(barH), 0x00000060u);
        const float barW = float(f2i(ease(c.bgmBarFrame, 60, 640)));
        if (barW > 0) {
            line(0.f, 384.f, barW, 384.f, colour(243), colour(243));
            line(640.f, 414.f, 640.f - barW, 414.f, colour(243), colour(243));
        }

        // Course info at bottom-left (F_27d7b0).
        const int infoAlpha = f2i(ease(f - 500, 60, 127));
        const int ruleW = f2i(ease(f - 500, 60, 420));
        if (ruleW > 0) line(0.f, 337.f, float(ruleW), 337.f, colour(243), 0x80808000u);
        if (infoAlpha > 0) {
            const uint32_t cInfo = less(colour(251), 127 - infoAlpha);
            text(1, 20.f, 320.f, courseName(c.course % 7), cInfo);
            const int tod = std::min(2, std::max(0, c.time));
            const std::string todWord = word(kTodNames + uint32_t(tod * 8));
            text(6, 20.f, 342.f, named(word(kTodFormat), todWord), cInfo);
            const int length = int(int16_t(u16(courseTable_ + 36 * (c.course % 7) + 22)));
            text(6, 27.f, 356.f, fill(word(kLapLenFormat), {double(length / 1000), double(length % 1000)}), cInfo);
        }
    } else {
        // Backdrop ramps black -> 220 (0..100), holds (100..240) and ramps back to black (240..320): untextured, so raw.
        const int bg = f2i(inAndOut(f, 100, 240, 320, 220));
        rect(left, 0, wide, 448, (uint32_t(bg) * 0x01010100u) | 0x80u);
    }
    release();
}

}  // namespace rrv

// ---- NEW ENTRY: SELECT DIFFICULTY, SAVE GAME DATA? ----

namespace rrv {

// F_2836b8: "NEW  ENTRY" in large orange letters, a line, and the words under it.
void Menus::newEntryHeading() {
    const std::string name = word(kNewEntryWord);
    vectorText(name, 320 - vectorWidth(name, 0.5098f) * 0.5f, 29, 0.5098f, colour(243), 0xb0);
    line(100, 33, 540, 33, colour(243), colour(243));
    const std::string note = word(kNewEntryLine);
    text(6, float(320 - width(6, note) / 2), 36, note, colour(251));
}

// F_284920: the band, between two lines, lined every 4 and darkened, its tiles (112 to 115,
// from file 761) in four rows, each row a step of their turn behind the one above. Here the
// band reaches the sides of a wider screen.
void Menus::newEntryBand(int frame) {
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    line(left, 106, right, 106, colour(243), colour(243));
    line(left, 320, right, 320, colour(243), colour(243));
    for (int y = 108; y < 320; y += 4) line(left, float(y), right, float(y), colour(128), colour(128));
    rect(left, 108, wide, 212, colour(129));
    static constexpr int kRows[4] = {108, 161, 214, 267};
    for (int c = int(std::floor(left / 64)); c * 64 < right; ++c)
        for (int r = 0; r < 4; ++r) sprite(112 + ((frame + 2 * r) / 2 % 4 + 4) % 4, float(c * 64), float(kRows[r]), kGrey);
}

// F_2837c8, in the original's order of calls; F_2836b8 before it.
void Menus::difficulty(const Difficulty& d) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    hold();
    if (d.fade > 0) rect(left, 0, right - left, 448, uint32_t(d.fade));
    newEntryHeading();
    const std::string title = word(kSelectDifficulty);
    text(2, float(320 - width(2, title) / 2), 68, title, colour(251));
    arrow(320, 150, 22, 0, colour(243));
    arrow(320, 266, 22, 1, colour(243));
    // The one chosen comes in from above or below as the choice went, the one before goes on
    // out the other way; going from EASY round to HARD counts as going down.
    const bool down = d.at - 1 == d.was || (d.at == 0 && d.was == 2);
    for (int k = 0; k < 3; ++k) {
        int by = 127;
        float off = 0;
        const float slide = ease(d.count, 18, 80);
        if (k == d.at) {
            by = f2i(127.f - ease(d.count, 18, 127));
            off = down ? 80.f - slide : slide - 80.f;
        } else if (k == d.was) {
            by = f2i(ease(d.count, 18, 127));
            off = down ? -slide : slide;
        }
        const std::string name = word(kDifficultyNames + uint32_t(8 * k));
        if (by < 127) vectorText(name, 350 - vectorWidth(name, 1.3f) * 0.5f, 226 + off, 1.3f, less(colour(243), by));
    }
    newEntryBand(d.frame);
    release();

    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(2);
    info(d.info);
}

// SAVE GAME DATA?: on NEW ENTRY's band, its YES and NO over the panel, as the user's video
// shows it.
void Menus::okNo(bool yes) {
    text(1, 252, 334, word(kEntryOkWord), colour(yes ? 248 : 251));
    text(1, 356, 334, word(kSaveNoWord), colour(yes ? 251 : 248));
    sprite(95, float(230 + (yes ? 0 : 106)), 334, colour(251));
}

void Menus::saveAsk(const SaveAsk& a) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    hold();
    if (a.fade > 0) rect(left, 0, right - left, 448, uint32_t(a.fade));
    // F_285548, state 5: the heading, SAVE DATA?, OK and NO with the dot at the chosen one, the band.
    newEntryHeading();
    const std::string q = word(kSaveData);
    text(8, float(320 - width(8, q) / 2), 202, q, colour(251));
    okNo(a.yes);
    newEntryBand(a.frame);
    release();
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(7);
    info(a.info);
}

// F_24dd80, in its order of calls, then F_28fab0 under it all. The letters' pictures (103 to
// 106) take colours 153 to 155 with an alpha of their own: 104 comes in over the first second,
// 105 from the half second over a second and a half, 103 and 106 with 104 again over the
// second; from the third second all fade a little.
void Menus::loadingText(int count) {
    if (!ready()) return;
    side(Centre);
    std::string s = word(kNowLoading);
    const std::string marks = word(kLoadingMarks);
    const size_t at = s.find("%c");
    if (at != std::string::npos) s.replace(at, 2, marks.size() == 4 ? marks.substr(size_t(count / 4 % 4), 1) : "");
    text(0, 428, 317, s, colour(251));
}

void Menus::loading(int count) {
    if (!ready()) return;
    if (!loadingReady_) { loadingText(count); return; }
    side(Centre);

    auto evalScale = [&](float dt, float scale, float& sx, float& sy) {
        if (dt <= 0.f) { sx = sy = 0.f; return; }
        if (dt >= loadKeys_[3].time) { sx = loadKeys_[3].sx * scale; sy = loadKeys_[3].sy * scale; return; }
        int idx = 1;
        while (idx < 3 && !(dt < loadKeys_[idx].time)) ++idx;
        const float t = (loadKeys_[idx].time - dt) / loadKeys_[idx].span;
        sx = (loadKeys_[idx - 1].sx * t + loadKeys_[idx].sx * (1.f - t)) * scale;
        sy = (loadKeys_[idx - 1].sy * t + loadKeys_[idx].sy * (1.f - t)) * scale;
    };

    auto drawPass = [&](int alpha, float tWave, float scale) {
        if (alpha <= 0) return;
        const uint32_t col = 0x80808000u | uint32_t(std::min(alpha, 128));
        const float fw = float(kLoadTexW), fh = float(kLoadTexH);
        for (int i = 0; i < kLoadGlyphCount; ++i) {
            const LoadGlyph& g = loadGlyphs_[i];
            const float dt = tWave - float(g.delay);
            if (dt <= 0.f) continue;
            float sx = 0.f, sy = 0.f;
            evalScale(dt, scale, sx, sy);
            const int cx = f2i(scale * float(int(g.x0) - 0x8000)) + 0x8000;
            const int cy = f2i(scale * float(int(g.y0) - 0x8010)) + 0x8010;
            const float gx0 = float(cx - f2i(sx * float(g.px))) / 16.f - 1728.f;
            const float gy0 = (float(cy - f2i(sy * float(g.py))) / 16.f - 1936.f) * 2.f;
            const float gx1 = float(cx + f2i(sx * float(g.uw - g.px))) / 16.f - 1728.f;
            const float gy1 = (float(cy + f2i(sy * float(g.vh - g.py))) / 16.f - 1936.f) * 2.f;
            if (gx1 <= gx0 || gy1 <= gy0) continue;
            const float x0 = x_ + gx0 * scaleX_, y0 = gy0 * scaleY_;
            const float x1 = x_ + gx1 * scaleX_, y1 = gy1 * scaleY_;
            const float u0 = float(g.u0) / 16.f, v0 = float(g.v0) / 16.f;
            const float u1 = float(g.u0 + g.uw) / 16.f, v1 = float(g.v0 + g.vh) / 16.f;
            const float in0 = (u0 + 0.5f) / fw, in1 = (v0 + 0.5f) / fh;
            const float in2 = (u1 - 0.5f) / fw, in3 = (v1 - 0.5f) / fh;
            const Renderer::HudCorner a{x0, y0, u0 / fw, v0 / fh, col, {in0, in1, in2, in3}};
            const Renderer::HudCorner b{x1, y0, u1 / fw, v0 / fh, col, {in0, in1, in2, in3}};
            const Renderer::HudCorner c{x0, y1, u0 / fw, v1 / fh, col, {in0, in1, in2, in3}};
            const Renderer::HudCorner d{x1, y1, u1 / fw, v1 / fh, col, {in0, in1, in2, in3}};
            const Renderer::HudCorner tri[6] = {a, b, c, c, b, d};
            r_.hudTriangles(Renderer::kMenuLoading, Renderer::kBlendAdd, tri, 6);
        }
    };

    const int a2 = count % 60;
    if (a2 >= 0 && a2 < 60)
        drawPass((a2 << 7) / 60, 60.f, float(a2) * 0.00333333318f + 0.8f);
    if (count >= 60) {
        const int a0 = (count - 59) % 60;
        if (a0 >= 1 && a0 <= 40)
            drawPass(128 - (a0 << 7) / 40, float(40 - a0), float(a0) * 0.00333333435f + 1.f);
    }
}

void Menus::welcome(int c, int frame, int fade) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    auto by = [&](int t, int n, float most) { return f2i(127.f - ease(t, n, most)); };
    auto tint = [&](int i, int alpha) { return (colour(i) & 0xffffff00u) | uint32_t(alpha & 255); };
    hold();
    if (fade > 0) rect(left, 0, right - left, 448, uint32_t(fade));
    sprite(218, 173, 164, less(colour(251), by(c - 210, 60, 127)));
    const uint32_t l = less(colour(243), by(c - 180, 60, 127));
    line(left, 200, right, 200, l, l);
    line(left, 202, right, 202, l, l);
    for (int k = 0; k < 3; ++k) {
        const std::string t = word(kWelcomeLines[k]);
        text(5, float(320 - width(5, t) / 2), float(208 + 12 * k), t, less(colour(251), by(c - 250 - 30 * k, 30, 127)));
    }
    if (c < 60) sprite(104, 0, 20, tint(153, f2i(ease(c, 60, 127))));
    if (c >= 60 && c < 120) {
        const int a = f2i(ease(c - 60, 60, 127));
        sprite(103, 0, 20, colour(153));
        sprite(104, 0, 20, tint(154, a));
        sprite(104, 0, 20, colour(153));
        sprite(106, 0, 20, tint(154, a));
    }
    if (c >= 30 && c < 120) sprite(105, 0, 20, tint(155, f2i(ease(c - 30, 90, 127))));
    if (c >= 120) {
        const int a = by(c - 150, 60, 95);
        sprite(103, 0, 20, tint(153, a));
        sprite(104, 0, 20, tint(154, a));
        sprite(105, 0, 20, tint(155, a));
        sprite(106, 0, 20, tint(154, a));
    }
    // F_28fab0: lines every 4, the dark, and one of the four tiles all over.
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), colour(128), colour(128));
    rect(left, 0, right - left, 448, colour(129));
    const int k = 116 + (frame / 2) % 4;
    for (int x = int(std::floor(left / 64)); x * 64 < right; ++x)
        for (int r = 0; r < 8; ++r) sprite(k, float(x * 64), float(r * 64), kGrey);
    release();
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(11);
    info(14);
}

void Menus::statusReport(int c, int frame, int fade, const Team& t, int message, int page) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    auto tint = [&](uint32_t col, int alpha) { return (col & 0xffffff00u) | uint32_t(alpha & 255); };
    hold();
    if (fade > 0) rect(left, 0, right - left, 448, uint32_t(fade));  // F_25a2d0, before it
    // The words come in from frame 160: F_250b20 writes each twice, 2 right and down in 246.
    const int less = f2i(127.f - ease(c - 160, 60, 127));
    const uint32_t face = this->less(colour(251), less), shade = this->less(colour(246), less);
    auto two = [&](int font, float x, float y, const std::string& w) {
        text(font, x, y, w, face);
        text(font, x + 2, y + 2, w, shade);
    };
    const std::string title = word(0x329bf8);
    two(7, float(320 - width(7, title) / 2), 88, title);
    two(8, float(320 - width(8, t.name) / 2), 128, t.name);
    two(7, 210, 167, word(0x329c08));
    char b[64];
    std::snprintf(b, sizeof b, "car number : %02d", t.number);
    two(7, 207, 198, b);
    // Under a thousand kilometres "%dkm", else "%d,%03dkm"; its "%d,%03d,%03dkm" is never
    // reached (F_24e298 asks for over 999999 of what is under 1000).
    const uint32_t km = t.metres / 1000;
    if (km < 1000) std::snprintf(b, sizeof b, "distance : %ukm", km);
    else std::snprintf(b, sizeof b, "distance : %u,%03ukm", km / 1000, km % 1000);
    two(7, 230, 227, b);
    // The team's colours (F_274638), three rows of four, then their shadow.
    const int in = f2i(ease(c - 160, 60, 127));
    for (int k = 0; k < 3; ++k) rect(327, float(169 + 4 * k), 60, 4, tint(teamColours_[size_t(k)], in));
    rect(329, 171, 60, 12, uint32_t(in));
    // The WELCOME's letters, faint, from frame 100.
    const int faint = f2i(ease(c - 100, 60, 16));
    sprite(103, 0, 0, tint(colour(153), faint));
    sprite(104, 0, 0, tint(colour(154), faint));
    sprite(105, 0, 0, tint(colour(155), faint));
    sprite(106, 0, 0, tint(colour(154), faint));
    for (int y = 0; y < 448; y += 4) line(left, float(y), right, float(y), colour(159), colour(159));
    rect(left, 0, right - left, 448, colour(158));
    const int k = 116 + (frame / 2) % 4;
    for (int x = int(std::floor(left / 64)); x * 64 < right; ++x)
        for (int r = 0; r < 8; ++r) sprite(k, float(x * 64), float(r * 64), colour(157));
    vignette(260, 140, 320, 176);
    rect(left, 0, right - left, 448, this->less(colour(156), f2i(127.f - ease(c - 80, 60, 127))));
    release();
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(11);
    info(message, 10, page);
}

namespace {
// The executable's "%s" or "%c" filled in, as F_2d4f90 does with one argument.
std::string filled(std::string f, const std::string& with) {
    const size_t at = f.find('%');
    if (at != std::string::npos && at + 1 < f.size()) f.replace(at, 2, with);
    return f;
}
}  // namespace

// Screen 19 of the original, each step in its order of calls under F_2836b8's heading.
void Menus::entry(const Entry& e) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    hold();
    if (e.fade > 0) rect(left, 0, right - left, 448, uint32_t(e.fade));
    newEntryHeading();
    auto centred = [&](int font, float y, const std::string& t, int c) { text(font, float(320 - width(font, t) / 2), y, t, colour(c)); };
    if (e.state <= 2) {
        // F_283ac8: the grid's lines, its arrows, its four rows of letters (each row one
        // picture, 120 on, eight rows in turn), BS, OK and EXIT, and under them the one chosen.
        for (int k = 0; k < 5; ++k) line(left, float(175 + 32 * k), right, float(175 + 32 * k), colour(132), colour(132));
        for (int k = 0; k < 15; ++k) {
            const float x = float(64 + 32 * k);
            line(x, 175, x, 303, colour(132), colour(132));
            line(x + 1, 175, x + 1, 303, colour(132), colour(132));
        }
        arrow(32, 200, 18, 0, colour(243));
        arrow(32, 280, 18, 1, colour(243));
        for (int r = 0; r < 4; ++r) sprite(120 + (r + e.scroll) % 8, 65, float(177 + 32 * r), colour(251));
        text(2, 549, 216, word(kBsWord), colour(251));
        text(2, 549, 248, word(kEntryOkWord), colour(251));
        text(2, 535, 280, word(kExitWord), colour(251));
        if (e.column < 14) rect(float(64 + 32 * e.column), float(175 + 32 * e.row), 32, 32, colour(134));
        else rect(512, float(175 + 32 * e.row), 128, 32, colour(134));
        // F_283e10: the step, the name's label and the name so far.
        const bool team = e.state == 1;
        centred(2, 68, word(team ? kTeamNameEntry : kDriverNameEntry), 251);
        text(0, 28, 120, word(team ? kTeamNameWord : kDriverNameWord), colour(248));
        const std::string& name = team ? e.team : e.driver;
        vectorText(name, 320 - vectorWidth(name, 0.5098f) * 0.5f, 162, 0.5098f, colour(243));
        if (!team) centred(5, 330, filled(word(kTeamNameLine), e.team), 251);
    } else if (e.state == 3) {
        // F_284028: the four paints side by side, 260 apart, the chosen in the middle in an
        // orange frame; they slide over in 20 frames, the one coming in from the far side.
        centred(2, 68, word(kSelectTeamPaint), 251);
        centred(5, 330, filled(word(kTeamNameLine), e.team), 251);
        centred(5, 346, filled(word(kDriverNameLine), e.driver), 251);
        text(0, 280, 116, filled(word(kTypeWord), std::string(1, char('A' + e.at))), colour(251));
        const int dir = (e.at == e.was - 1 || e.at == e.was + 3) ? -1 : 1;
        for (int k = 0; k < 4; ++k) {
            static constexpr int kStep[4] = {3, 0, 1, 2};
            const int base = k == 3 ? -520 * dir : 260 * (k - 1);
            const int x = base + f2i(ease(20 - e.count, 20, float(260 * dir)));
            int frameBy = 127, backBy = 127;
            if (k == 1) {
                frameBy = f2i(127.f - ease(e.count, 20, 127));
                backBy = f2i(127.f - ease(e.count, 20, 118));
            } else if ((dir == -1 && k == 2) || (dir == 1 && k == 0)) {
                frameBy = f2i(127.f - ease(20 - e.count, 20, 127));
                backBy = f2i(127.f - ease(20 - e.count, 20, 118));
            }
            sprite(99 + (e.at + kStep[k]) % 4, float(x), 142, colour(251));
            sprite(111, float(x + 205), 136, less(colour(248), frameBy));
            sprite(111, float(x + 205), 136, colour(251));
            rect(float(x + 212), 143, 212, 132, less(colour(133), backBy));
        }
    } else {
        // F_284588: the names on two bars, the paint in its orange frame, OK and NO.
        centred(2, 68, word(kStartYourTeam), 251);
        text(0, 140, 118, word(kTeamNameWord), colour(251));
        text(0, 304, 118, e.team, colour(246));
        text(0, 121, 142, word(kDriverNameWord), colour(251));
        text(0, 304, 142, e.driver, colour(246));
        for (float y : {116.f, 140.f}) {
            rect(left, y, 300 - left, 18, 0x00000060u);
            rect(300, y, right - 300, 18, 0xd0d0d060u);
        }
        sprite(99 + e.paint, 0, 174, colour(251));
        sprite(111, 208, 167, colour(248));
        rect(215, 174, 212, 132, colour(133));
        okNo(e.yes);
    }
    newEntryBand(e.frame);
    release();
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(e.state <= 2 ? 16 : e.state == 3 ? 1 : 7);
    info(e.info);
}

// ---- SELECT SAVE FILE / SELECT LOAD FILE ----

void Menus::saveFiles(const SaveFiles& s) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const int dim = s.busy ? 80 : 0;
    hold();
    if (s.fade > 0) rect(left, 0, right - left, 448, uint32_t(s.fade));
    if (!s.prompt.empty()) {
        for (const SaveFiles::Line& l : s.prompt) text(8, l.x >= 0 ? l.x : float((640 - width(8, l.text)) / 2), l.y, l.text, colour(251));
        const int half = f2i(ease(s.promptCount, 18, 315));
        line(float(320 - half), 128, float(320 + half), 128, colour(243), colour(243));
    }
    // F_2a9fc8: YES and NO, the one chosen orange.
    if (s.ask >= 0) {
        const std::string y = word(kBigYes), n = word(kBigNo);
        vectorText(y, 125, 188, 1.3f, colour(243), s.ask == 0 ? 0xb0 : 0xb5);
        vectorText(n, 420, 188, 1.3f, colour(243), s.ask == 1 ? 0xb0 : 0xb5);
    }
    if (s.prompt.empty()) {
    // F_2ad418: the title and its line, fading out to the right.
    text(0, 14, 39, word(s.load ? kSelectLoadFile : kSelectSaveFile), colour(251));
    line(8, 55, 210, 55, colour(243), colour(243));
    line(210, 55, 310, 55, colour(243), colour(243) & 0xffffff00u);
    // F_2a9510: the three files, the one chosen orange on a pill that widens as it is chosen.
    char b[64];
    for (int i = 0; i < 3; ++i) {
        std::string f = word(kFileWord);
        std::snprintf(b, sizeof b, f.c_str(), i + 1);
        text(0, 40, float(90 + 20 * i), b, less(colour(i == s.at ? 248 : 251), dim));
    }
    sprite(95, 10, float(90 + 20 * s.at), less(colour(251), dim));
    {
        std::snprintf(b, sizeof b, word(kFileWord).c_str(), s.at + 1);
        const int half = f2i(ease(s.count, 18, float(width(0, b) / 2)));
        const uint32_t pill = less(colour(251), std::min(127, f2i(127.f - ease(s.count, 18, 127)) + dim));
        const float y = float(86 + 20 * s.at);
        sprite(84, 28, y, pill, float(2 * half + 14));
        sprite(88, float(2 * half + 42), y, pill);
    }
    sprite(95, 335, 270, colour(251));
    const SaveFiles::File& f = s.files[s.at];
    if (!f.used) text(6, 360, 272, word(kDataEmpty), colour(251));
    else {
        text(6, 360, 272, f.team, colour(251));
        std::string fmt = word(kDifficultyLine);
        std::snprintf(b, sizeof b, fmt.c_str(), word(kFileDifficulties + uint32_t(8 * std::clamp(f.difficulty, 0, 2))).c_str());
        text(6, 360, 288, b, colour(251));
        fmt = word(kDistanceLine);
        std::snprintf(b, sizeof b, fmt.c_str(), std::to_string(f.metres / 1000).c_str());
        text(6, 360, 305, b, colour(251));
        std::snprintf(b, sizeof b, word(kCarsLine).c_str(), f.cars);
        text(6, 360, 320, b, colour(251));
        std::snprintf(b, sizeof b, word(kEnginesLine).c_str(), f.engines);
        text(6, 360, 335, b, colour(251));
    }
    }
    release();

    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(s.ask >= 0 ? 7 : s.busy ? 0 : s.prompt.empty() ? 2 : 11);
    info(s.info, kMemoryCardMessages);
}

// ---- RIDGE CITY FM ----

// F_291cf8: the title, the time between two arrows. The original's letters there are of a
// page this port does not read; the menus' own stand in for them, where it puts them.
void Menus::fmTime(int at, int fade) {
    if (!ready()) return;
    backdrop();
    side(Centre);
    static const char* const kTimes[3] = {"DAY", "EVENING", "NIGHT"};  // 0x32da58, its 12-byte rows
    const std::string title = "SELECT TIME OF DAY";                      // 0x32da80
    const std::string item = kTimes[std::clamp(at, 0, 2)];
    const float tx = 350 - art_.width(6, title.c_str()) / 2, ix = 320 - art_.width(6, item.c_str()) / 2;
    text(6, tx + 2, 72, title, kBlack);
    text(6, tx, 70, title, kGreen);
    text(6, ix + 2, 222, item, kBlack);
    text(6, ix, 220, item, kWhite);
    arrow(82, 202, 24, 2, kBlack);
    arrow(80, 200, 24, 2, kOrange);
    arrow(562, 202, 24, 3, kBlack);
    arrow(560, 200, 24, 3, kOrange);
    if (fade > 0) rect(screenLeft(), 0, screenRight() - screenLeft(), 448, uint32_t(std::min(fade, 0x80)));
}

// F_2a50d8's words (F_2a47f0) and arrows (F_2a4a58): its line at 357, the track at (102, 336),
// the artist across 368 (DRFTDVL's in two lines), the title in quotes across 392, [ REPEAT ]
// to 566 at 338; with no program the station's. Each in colour 246 over 243 two lower.
void Menus::radio(const Radio& r) {
    if (!ready() || !r.shown) return;
    side(Centre);
    const int a = std::clamp(int(r.words * 128 + 0.5f), 0, 128);
    auto faded = [&](uint32_t c) { return (c & 0xffffff00u) | uint32_t(int(c & 0xff) * a / 128); };
    const uint32_t top = faded(colour(246)), under = faded(colour(243));
    constexpr int kFont = 2;
    auto say = [&](const std::string& s, float x, float y) {
        text(kFont, x + 2, y + 2, s, under);
        text(kFont, x, y, s, top);
    };
    auto centred = [&](const std::string& s, float y) { say(s, 320 - art_.width(kFont, s.c_str()) / 2, y); };
    line(62, 357, 578, 357, faded(colour(137)), faded(colour(137)));
    char b[32];
    if (r.prog < 0) {
        centred("76.5Mhz RIDGE CITY FM", 368);  // 0x32de18
        say("TRACK: --", 102, 336);
        centred("\"Music Player\"", 392);
    } else {
        std::snprintf(b, sizeof b, "TRACK: %02d", r.prog + 1);
        say(b, 102, 336);
        if (r.prog == 1) {  // too long for a line
            centred("Takeshi Ueda", 359);
            centred("(THE MADCAPSULEMARKETS)", 375);
        } else {
            centred(r.artist, 368);
        }
        centred("\"" + r.title + "\"", 392);
        arrow(78, 376, float(12 + r.arrow[0]), 2, under);
        arrow(76, 374, float(12 + r.arrow[0]), 2, top);
        arrow(565, 376, float(12 + r.arrow[1]), 3, under);
        arrow(563, 374, float(12 + r.arrow[1]), 3, top);
    }
    if (r.repeat) say("[ REPEAT ]", 566 - art_.width(kFont, "[ REPEAT ]"), 338);
}

}  // namespace rrv
