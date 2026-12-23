// The menus before a race. The main menu, the choice of mode, Time Attack's SELECT COURSE and
// SELECT GRAND PRIX are drawn as the original draws them; the options and the notices, whose
// screens the original builds around a career this game does not have, are laid out here from
// the main menu's own parts.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "data/figure.h"
#include "data/menuart.h"
#include "game/save.h"
#include "render/renderer.h"

namespace rrv {

class Menus {
public:
    explicit Menus(Renderer& r) : r_(r) {}
    // False: this disc's menus are not where they are expected; a plain menu does then.
    bool load(Disc& disc);
    bool ready() const { return art_.ready(); }

    enum { kNewEntry, kContinue, kVs, kLoad, kOption, kTopItems };
    // `frame`: since the menu came up, for the words that run up its foot.
    // `motion`, `pose`: the figure's, and its frame.
    void top(int frame, int chosen, int motion, int pose);
    int figureFrames(int motion) const { return figure_.ready() ? figure_.frames(motion) : 0; }

    // SELECT GAME MODE and SELECT RACE MODE: a moving picture of the choice between two
    // arrows, with the team above and the information panel below.
    struct Modes {
        std::string title, name, notes[2];
        int clip = 0;              // the picture: one of bundle 682's
        bool swap = false;         // with red and green swapped, as for leaving
        int counter = 0;           // frames since the picture began; it shows every second one
        int frame = 0;             // of the menus, for the tiles behind
        int fade = 0;              // black over the choice while it comes in, 0x80 = all
        int info = 0;              // the information's message
        int out = 0;               // black over all of it while it goes, 0x80 = all
    };
    struct Team { std::string name; int number = 0; uint32_t metres = 0; uint32_t stripes[3] = {}; };
    void modes(const Modes& m, const Team& t);
    // The information and the buttons under it begin again, as when the menus are entered.
    void resetPanel();

    // Time Attack's SELECT COURSE, as the original draws it (F_277cd8, F_277890); Free Run
    // shows only the lap length (F_2791b8).
    struct Rank { std::string name; int ms = 0; };
    struct Courses {
        std::vector<int> list;   // the courses to choose from, the original's numbers; 7 on: backwards
        int at = 0, was = 0;     // in the list: the one chosen and the one before
        int page = 0, pageWas = 0;          // of the information, the same
        int count = 0, pageCount = 0;       // frames since each changed
        int frame = 0;                      // of the menus, for the tiles behind
        int fade = 0;                       // black over it all, 0x80 = all
        bool freeRun = false;               // F_2791b8: lap length only, no records or pages
        // The records of the course chosen, in its class; the sectors of the fastest lap.
        Rank laps[5], totals[5];
        int sectors[3] = {};
        bool rival = false;                 // a duel's rival still holds the first place: the R
    };
    void courses(const Courses& c);

    // SELECT GRAND PRIX, as the original draws it (F_262508): the classes, then a class's GP
    // with its sponsors, then its rounds one after another. What it shows is counted by the
    // game as the original counts it, frame by frame.
    struct GrandPrix {
        int view = 0;       // what is drawn: 0 the classes, 2 the GP, 4 its rounds
        int count = 0;      // frames, as the original counts them on each
        int classCount = -1;  // the count "CLASS" comes in by as a class is taken; -1: not shown
        int moved = 0;      // frames since the choice moved
        int out = 0;        // frames since the GP was taken, darkening it
        int cls = 0;        // STANDARD, EXTRA, MAXIMUM
        int classes = 2;    // how many classes there are after STANDARD
        int series = 0;     // of EXTRA's four
        int dir = 1;        // the way EXTRA's series last turned: 1 down, -1 up
        bool locked[4] = {};  // EXTRA's series that cannot be entered
        int gp = 0;         // the GP: BASIS, EXTRA's four, MAXIMUM's
        int row = 0;        // its courses' row of the tables (6: EXTRA's first three's once five are won)
        int difficulty = 0; // the career's: 0 EASY, 1 NORMAL, 2 HARD; picks its five names
        int frame = 0;      // of the menus, for the tiles behind
        int fade = 0;       // black over it all but the panel and the team, 0x80 = all
        int info = 0, guide = 0;  // the information's message, the buttons under it
    };
    void grandPrix(const GrandPrix& g, const Team& t);
    // Where in its turn a GP's round is, on the original's count: each is shown for 500 frames,
    // fading in from 1540 and out by 80.
    static int roundPhase(int count, int round) { return ((4 - round) * 500 + count + 1120) % 2000; }

    // Time Attack's SELECT T.A. CLASS, as the original draws it (F_280840): STANDARD, EXTRA, DUEL.
    struct TaClass {
        int count = 0;      // frames, 0..80
        int moved = 0;      // frames since the choice moved
        int cls = 0;        // 0 STANDARD, 1 EXTRA, 2 DUEL
        int classes = 3;    // how many classes are shown (1..3)
        int frame = 0;      // of the menus, for the tiles behind
        int fade = 0;       // black over it all but the panel and the team, 0x80 = all
        int info = 2;       // the information's message (part 3 of bundle 526)
    };
    void taClass(const TaClass& ta, const Team& t);

    // Free Run's and Time Attack's SELECT Time of Day (F_2792a0): DAY, EVENING, NIGHT.
    struct TimeOfDay {
        int course = 0;   // 0..6
        int at = 0;       // index into course's available times (0..count-1)
        int was = 0;      // previous index
        int count = 0;    // frames since choice changed
        int fade = 0;     // black over it all but panel and team, 0x80 = all
        int info = 26;    // message index in part 4 of bundle 526
    };
    void timeOfDay(const TimeOfDay& tod, const Team& t);
    // OPTION: its list and its screens (menus_options.cpp).
    static constexpr int kOptionItems = 6;
    static const char* const kOptionNames[kOptionItems];
    struct Options {
        enum Page { kList, kPad, kSound, kBright, kTime };  // kTime: RIDGE CITY FM's (F_291cf8)
        struct Row { std::string name, value; };
        int page = kList, at = 0;
        int count = 0;            // 0 to 60 the lines come in; 100 to 130 the choice goes up
        int fade = 0, info = 0, guide = 0, frame = 0;
        bool leaving = false;     // or coming in
        bool off[kOptionItems] = {};
        int row = 0, rowCount = 0;  // of a screen's own; frames since it changed
        std::vector<Row> rows;    // the pad's
        bool waiting = false;     // for a button
        int volume[3] = {};
        bool mono = false;
        std::string song;
        int brightness = 0;
        int time = 0, pressed = -1;  // DAY, EVENING, NIGHT; the arrow last used
    };
    void options(const Options& o);
    // RIDGE CITY FM's words over the radio's run (F_2a50d8).
    struct Radio {
        bool shown = true;      // 0x332cc0: the line, the program, the arrows
        int prog = -1;          // the program on, -1 none
        std::string artist, title;
        bool repeat = false;
        float words = 1;        // how far these are in
        float logo = 0;         // and the station's mark with its green
        bool logoOut = false;   // on its way out
        float help = 0;         // and what the buttons do
        int frame = 0;          // for the noise
        int arrow[2] = {};      // the arrows' swell
    };
    void radio(const Radio& r);

    // Free Run's SELECT Car Class (F_280340): STANDARD, EXTRA, DUEL with side-profile cars.
    struct CarClass {
        int count = 20;   // frames since choice changed
        int cls = 0;      // 0 STANDARD, 1 EXTRA, 2 DUEL
        int was = 0;      // previously chosen class (for slide-out animation)
        int classes = 3;  // number of classes shown (1..3)
        int frame = 0;    // of the menus, for the tiles behind
        int fade = 0;     // black over it all but panel and team, 0x80 = all
        int info = 20;    // message index in part `part` of bundle 526
        int part = 4;     // Free Run's; Duel's 2
    };
    void carClass(const CarClass& cc, const Team& t);

    // DUEL's SELECT DUEL (F_27fc00).
    struct DuelSelect {
        std::vector<int> list;  // those open: 0..3, 4 BATTLE ROYAL
        int at = 0, was = 0;    // in the list: the one chosen and the one before
        bool won = false;       // the one chosen, before
        int count = 18;       // frames since the choice changed
        int frame = 0;        // of the menus, for the tiles behind
        int fade = 0;         // black over it all but panel and team, 0x80 = all
        int info = 2;         // message index in part 2 of bundle 526
        int course[5] = {};   // each duel's course
    };
    void duel(const DuelSelect& d, const Team& t);

    // SELECT YOUR CAR (F_266ef0, F_268b88): car, engine, transmission and OK confirmation.
    struct CarSelect {
        int phase = 0;         // 0 car, 1 engine, 2 transmission, 3 confirmation
        int count = 0;         // frames on phases 0..2 (intro < 270)
        int transAnim = 0;     // 0..16 for AT/MT crossfade
        int fade = 0;          // black over HUD & 3D (see fadePanel), 0x80 = all
        int sceneFade = 0;     // black over 3D scene only (behind HUD & title), 0x80 = all
        int entry = 0;         // index into table 0x303848 (0..21)
        int prevEntry = -1;    // -1: "----"
        int nextEntry = -1;    // -1: "----"
        int numItems = 1;      // cars in the carousel
        int numEngines = 1;    // 1 or 2 engines for the selected body
        bool manual = false, fadePanel = true;
        int info = 63, guide = 1;
    };
    void carSelect(const CarSelect& c);

    // Course Introduction (F_265c50, F_27d7b0, F_24e9c8, F_2b5238).
    struct CourseIntro {
        int frame = 0, bgm = 2, bgmWas = 2, songs = 14, bgmCount = 12, bgmBarFrame = 0;
        int course = 0, time = 0, mode = 0, gp = 0, round = 0, taClass = 0, fade = 0;
        int duel = 0;  // mode 1's: 0..3, 4 BATTLE ROYAL
        bool reverse = false, hasLogo = false;
    };
    void courseIntro(const CourseIntro& c);
    void setIntroLogo(const Page& logo);
    // The line under a race's logo (the table at 0x304358), by the original's mode number.
    // Of the table of GP names: the career's five (and MAXIMUM's) for each difficulty, as the
    // original picks them, 5 * difficulty + GP (F_262508; 0x1e2b9bd, 0x1e2b98a).
    std::string gpName(int k, int difficulty) const;
    std::string raceSubtitle(int mode, int gp, int duel, int taClass) const;
    static int bgmRowForTrack(const Disc& disc, int trackNo);
    std::string songLabel(int bgm) const;

    // NEW ENTRY's SELECT DIFFICULTY, as the original draws it (F_2836b8 its heading, F_2837c8,
    // F_284920 the band): HARD, NORMAL, EASY one under another, the chosen sliding in.
    struct Difficulty {
        int count = 18;     // frames since the choice moved (0x1e2f060)
        int at = 1, was = 1;  // 0 HARD, 1 NORMAL, 2 EASY (0x1e2f070, 0x1e2f078)
        int frame = 0;      // of the menus, for the tiles of the band
        int fade = 0;       // black over it all but the panel
        int info = 5;
    };
    void difficulty(const Difficulty& d);
    // NEW ENTRY's next steps, screen 19 of the original (F_285548): TEAM NAME ENTRY and DRIVER
    // NAME ENTRY (F_284bb0 with F_283ac8, F_283e10), SELECT TEAM PAINT (F_284028), START YOUR
    // TEAM AS: (F_284588), each on the band.
    struct Entry {
        int state = 1;            // 1 team name, 2 driver name, 3 paint, 4 the names and paint to be taken
        std::string team, driver;
        int column = 0, row = 0, scroll = 0;  // the letter chosen (0x332ab4, 0x332ab8, 0x332abc)
        int count = 20;           // frames since the paint moved (0x1e2f05c)
        int at = 0, was = 0;      // the paint, TYPE A to D, and the one before (0x1e2f06c, 0x1e2f074)
        int paint = 0;            // taken (0x1e2ba2a)
        bool yes = true;
        int frame = 0, fade = 0, info = 9;
        bool design = false;      // DESIGN's: on WELCOME's tiles, darkened above and below, part 12's words
    };
    void entry(const Entry& e);
    // The WELCOME after NEW ENTRY (F_24dd80 over F_28fab0): its letters come in a piece at a time
    // over the first two seconds, then the radio's mark, the lines and the three lines of words.
    void welcome(int count, int frame, int fade);
    // STATUS REPORT (screen 20, states 3 to 5; F_24e298) after LOAD or CONTINUE: the team's
    // name, colours, number and distance over the WELCOME's letters and tiles; under it the
    // information tells message `message` of part 10, page `page`. `fade`: the black over it.
    void statusReport(int count, int frame, int fade, const Team& t, int message, int page);
    // What the information's codes 38 to 57 fill in (F_250e68): the team's name, how far it
    // has driven, its car's number, the Grand Prix chances left, and the event being told
    // (`event` counts from 1; 0: none) of the history `events` (four bytes each).
    struct InfoData {
        std::string team;
        uint32_t metres = 0;
        int car = 99, chances = 0, event = 0;
        const uint8_t* events = nullptr;
        int eventBytes = 0;
    };
    void infoData(const InfoData& d) { infoData_ = d; }
    void infoAgain() { infoAgain_ = true; }    // the original's 0x1e2f084: typed out anew
    bool infoMore() const { return infoMore_; }  // another page follows (0x1e2f276)
    // Animated "Now Loading" (F_245c48 / F_245ac8 / F_2443f8): ten glyphs fading in and swelling
    // outward from the centre over a 60-frame cycle, falling back to loadingText().
    void loading(int count);
    // NOW LOADING, as F_27ac28 and F_27c1e0 draw it while saving/loading: on black, in font 0
    // and colour 251 at (428, 317), with a mark that turns a step every four frames.
    void loadingText(int count);
    // SAVE DATA? after NEW ENTRY, on the same band (F_285548, state 5): OK or NO.
    struct SaveAsk {
        bool yes = true;
        int frame = 0, fade = 0, info = 0;
    };
    void saveAsk(const SaveAsk& a);
    // SELECT SAVE FILE and SELECT LOAD FILE (F_2ad418, F_2af120) and their three files (F_2a9510).
    struct SaveFiles {
        struct File {
            bool used = false;
            std::string team;
            int difficulty = 0;
            uint32_t metres = 0;
            int cars = 0, engines = 0;
        };
        bool load = false;
        int at = 0;         // the file chosen
        int count = 18;     // frames since the choice moved
        int fade = 0;
        bool busy = false;  // saving: no button does anything
        bool shown = true;  // the files; without them, only the card's words
        bool dim = false;   // the files (and the cubes behind) darkened under the card's words
        int ask = -1;       // YES (0) or NO (1) chosen, large (F_2a9fc8); -1 not asked
        // The card's words in place of the files (F_2ac8b0, F_2acb40, F_2ad418): each at its
        // place, x -1 centred, over a line that opens out from the middle in 18 frames.
        struct Line { std::string text; float x = -1, y = 0; };
        std::vector<Line> prompt;
        int promptCount = 0;
        int info = 0;
        File files[3];
    };
    void saveFiles(const SaveFiles& s);
    // OPTIONS' REPLAY: the replays kept (menus_replays.cpp).
    struct Replays {
        static constexpr int kFiles = 10;
        struct File {
            bool used = false, good = false;  // there; and could be read
            std::string title, race;          // the mode; which of its races, if it has more
            int round = 0;                    // a Grand Prix's, from 1
            int course = 0, car = 0, total = 0, best = 0, place = 0, cars = 1, laps = 0;
        };
        int at = 0, count = 18;  // the file chosen; frames since the choice moved
        int fade = 0;
        int ask = -1;            // to delete it: YES (0) or NO (1) chosen; -1 not asked
        File files[kFiles];
    };
    void replays(const Replays& s);

    // ---- The factory's DESIGN, GARAGE and RECORD, and what is won after a race
    // (menus_factory.cpp) ----
    // SELECT GARAGE and SELECT DESIGN (F_27c1e0, F_28b330): their choices, each with a note.
    struct FactoryList {
        int which = 0;      // 0 GARAGE, 1 DESIGN
        int at = 0;         // GARAGE: CAR, ENGINE, TROPHY, MEDAL, EXIT; DESIGN: TEAM NAME, CAR DESIGN, CAR NUMBER, EXIT
        bool number = true; // DESIGN's CAR NUMBER there
        int count = 0;      // frames since the choice moved
        int frame = 0, fade = 0, info = 1;
    };
    void factoryList(const FactoryList& f);
    // GARAGE's views' words, over what the game draws: VIEW ENGINE, CAR, TROPHY or MEDAL.
    enum Show { kShowEngine, kShowCar, kShowTrophy, kShowMedal };
    void garageView(Show show, bool one, int fade, int info);
    // SELECT RECORD (F_28ac98). `pages`: those there are, of LATEST REPORT, HISTORY, GRAND PRIX,
    // DUEL, TA:STANDARD, TA:EXTRA, TA:DUEL, 99 TRIAL, PAC-MAN, EXIT, with how many sheets.
    struct Record {
        struct Page { int page = 0, sheets = 1; };
        std::vector<Page> pages;
        int at = 0, was = 0, sheet = 0;
        int count = 18, sheetCount = 18, lapCount = 18;  // frames since each changed
        bool laps = false;    // a class's best laps in place of its best races
        int frame = 0, fade = 0;
        int cars = 0, engines = 0;
    };
    void record(const Record& r, const SaveData& s, const std::string& team);
    static constexpr int kRecordPages = 10;
    // DESIGN's CAR DESIGN (F_28c758 its bar, F_28cac0 its panel) over the car the game draws.
    struct Design {
        enum Panel { kMain, kPattern, kColour, kUserSet, kSamples, kCar, kWheel };
        Panel panel = kMain;
        int at = 0, count = 0;    // the choice, frames since it moved
        int car = 0;              // its name
        std::vector<int> cars;    // CHANGE CAR's
        int patterns = 3;         // PATTERN's, as many as are open
        TeamDesign design;
        // SELECT COLOR's steps: 0 EDIT or PALLETE, 1 and 2 which of the four for each, 3 the
        // sliders, 4 the palette.
        int step = 0, colour = 0, open = 0;  // `open`: 0 to 18 as it opens
        int slider = 0, column = 0, row = 0;
        int flash = 0, count2 = 0;  // of the colour chosen; of the car's turning
        int frame = 0, fade = 0, info = 0, guide = 2;
        int loading = -1;         // NOW LOADING's count
    };
    void design(const Design& d);
    // Its names (F_284bb0 with F_283e10 over WELCOME's tiles) are NEW ENTRY's, and so are the
    // four paints; `Entry::design` puts them on those tiles.
    // SELECT NUMBER (F_2c0868): two drums of figures. `roll`: frames each has still to turn, up
    // above 0 and down below.
    struct Number { int value = 99, column = 0, count = 0, lit[2] = {}, roll[2] = {}, frame = 0, fade = 0, info = 27; };
    void number(const Number& n);
    // What is won: the race's name (F_26a8a0), "YOU'VE WON..." coming and going (`words`, its
    // alpha), over what the game draws; then, `ask`, SAVE GAME DATA? (F_26ad30).
    struct Award {
        std::string subtitle;
        int words = 0, wordsY = 190;
        bool ask = false, yes = true;
        std::vector<std::string> items;  // the menu after it, if any: the one chosen, since when
        int at = 0, count = 0;
        int fade = 0, info = 0, part = 0;  // `part`: of the race's messages (file 528 + its mode)
        bool guide = true;
    };
    void award(const Award& a);
    // How the race went, before what it won and SAVE GAME DATA? (result.cpp): each mode's own
    // page over the course's plan.
    struct Result {
        enum Page {
            kGp,        // F_26b2c0
            kTimes, kNewTimes, kTimeRanks,     // F_26dea8: the race, a place to be named, the rankings
            kDistance,  // F_270388
            kLaps, kNewLaps, kLapRanks,        // F_2708c8
            kPac,       // F_272210
            kLost       // the picture of a duel or PAC-MAN lost (F_26d1b0, F_272210)
        };
        Page page = kGp;
        std::string subtitle;
        // The choices, each on its own of the four rows.
        struct Item { int row = 0; std::string name; };
        std::vector<Item> items;
        int at = 0, count = 18;         // the one chosen, frames since it moved
        int fade = 0, white = 0;
        int info = 0;
        int course = 0;
        bool reverse = false;
        int frame = 0;                  // for the tiles
        // The race: its laps, those driven, all of them; its end reached; its place from 0.
        int laps = 3, total = 0, place = 0, round = 0, metres = 0;
        std::vector<int> lapMs;
        bool finished = false, passed = false;
        int dialog = 0;                 // QUIT GP? in, of 18
        bool sectors = false;           // Time Attack's second page
        int split[3] = {}, bestSplit[3] = {}, bestLap = 0;
        // Where it stands in the rankings from 0, -1 not; the name for it and the letter changed.
        int totalPlace = -1, lapPlace = -1;
        std::string name;
        int column = 0, glow = 0;
        bool lapRanks = false;
        const SaveData::Rank* totals = nullptr;
        const SaveData::Rank* bests = nullptr;
        const SaveData::TrialRank* trials = nullptr;
    };
    void result(const Result& r);
    // The new car's or engine's words over it (F_27e568, F_27ebe0): its maker and name, its
    // grade and sizes, "You've got a new car" (not in GARAGE's demo); the black of F_25a2d0
    // and F_25a210 over them.
    struct Present { bool engine = false, demo = false; int body = 0, engineId = 0, frame = 0, fade = 0; };
    void presentation(const Present& p);
    bool loadRaceMessages(Disc& disc, int mode);  // those

    struct Item { std::string name, value; bool enabled = true; };
    void list(const std::string& label, const std::vector<Item>& items, int chosen, const std::string& note);
    void message(const std::string& label, const std::string& text);

private:
    std::vector<uint8_t> introFont_, introPos_;
    void stripsRotX(int g, float xCenter, float gx, float gy, float gscale, float rotRad, uint32_t colour);
    void introVectorWord(int entryIdx, float xCenter, float rotRad, uint32_t colour);
    enum Side { Left, Centre, Right };
    void side(Side s);
    void quad(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float uw, float vh, float pw, float ph, uint32_t colour);
    void quad(float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t colour) {
        quad(Renderer::kMenu, x, y, w, h, u, v, uw, vh, MenuArt::kW, MenuArt::kH, colour);
    }
    // `du`: from further along the texture than the sprite's own place.
    void sprite(int id, float x, float y, uint32_t colour, float w = -1, float du = 0);
    // A picture that fills the original's width, out to a wider screen's sides: its first and
    // last columns stretched there, as the GS draws past a clamped texture's edge.
    void across(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float pw, float ph, uint32_t colour);
    float screenLeft() const { return -x_ / scaleX_; }  // the screen's sides, on the original's
    float screenRight() const;                          // 640 wide one
    float text(int font, float x, float y, const std::string& s, uint32_t colour);
    int width(int font, const std::string& s) const;  // as the original measures, with any font's steps
    void plate(int body, int end, float x, float y, float to);
    void header(const std::string& label);
    void backdrop();
    void figure(int motion, int frame);
    void quiet(const std::string& s, float x, float y8, int alpha);  // the small grey words, on eighths
    // Plain shapes, coloured at each corner.
    void triangle(const float* xy, const uint32_t* colours);
    void line(float x0, float y0, float x1, float y1, uint32_t c0, uint32_t c1);
    void rect(float x, float y, float w, float h, uint32_t colour);
    uint32_t colour(int i) const;  // of the original's table of colours
    // The parts of the choice of mode.
    void tiles(int frame);
    void picture(int clip, int frame, bool swap);
    void arrow(float x, float y, float size, int dir, uint32_t colour);
    void team(const Team& t);
    void logo(const std::string& name, float x, float y, float scale);
    // `part`: of the bundle of messages, as the screen has chosen it (F_250c48); SELECT GRAND
    // PRIX has its own.
    void info(int message, int part = 0, int page = 0);
    void raceInfo(int message);  // of the race's own messages
    void guide(int kind);
    void typed(const uint8_t* table, size_t size, int message, int which, int page);
    void buttons(int kind, uint32_t colour, uint32_t lines);

    // While a screen is drawn in the original's order its calls are held, then given out last
    // first: the original puts each call before those already in its list of drawing.
    void put(Renderer::HudPage page, const Renderer::HudCorner* c, int n);
    void hold() { holding_ = true; }
    void release();
    void newCall() { newCall_ = true; }
    uint32_t less(uint32_t colour, int by) const;  // F_2582e0: the alpha `by` lower
    std::string word(uint32_t address) const;      // as the executable has it, with its codes
    // SELECT COURSE's parts.
    void courseInfo(const Courses& c, int course);
    void courseRow(const Courses& c, int row, int course, float left);
    // F_2765e8 and F_285c08: one of a list's seven rows, `at` of its `n` chosen `t` frames ago.
    void listRow(int row, const std::string& name, int at, int was, int n, int t, float left, bool backwards);
    void listBand(float left);
    void pill(int body, int cap, int half, float y, float left, uint32_t colour);  // F_24c818 and its cap
    void coursePictures(const Courses& c);
    // Of the factory's screens.
    void choices(const std::vector<Result::Item>& items, int at, int count);  // F_26a9d0
    void raceHeading(const std::string& subtitle);                            // F_26a8a0
    void nameLetters(const Result& r);                                        // of F_26dea8 and F_2708c8
    void both(int font, float x, float y, const std::string& s, uint32_t face, uint32_t shade);  // F_250b20
    void band(int y, int w, int count);                    // F_27bd38
    void recordBackground(int course, int frame, int count);  // F_277390
    void optionList(const Options& o);
    void optionPad(const Options& o);
    void optionSound(const Options& o);
    void optionBright(const Options& o);
    void optionTime(const Options& o);
    void blocks(int n, float x, float y, uint32_t c);
    void moreSheets(uint32_t c251, uint32_t c243);
    void panel();                                          // the information's box
    void colourList(const Design& d);                      // F_28b948
    void lines(int c, int from = 0, int to = 448);         // every 4 rows
    void vignette(int rx, int ry, int cx, int cy);
    bool slotted(int course);  // its pictures in the page; loaded if they were not
    bool slottedTime(int time);  // time-of-day backdrop photo in coursePage_
    void slotSprite(int id, int course, float x, float y, uint32_t colour);
    std::string courseName(int course) const;
    // SELECT GRAND PRIX and SELECT YOUR CAR's parts.
    // F_258d98. `base`: where in the table of colours the letter's own colours begin, the byte
    // above the low one of F_259800's second argument (0xb3 white; NEW ENTRY's 0xb0 orange).
    void strips(const std::vector<uint8_t>& font, int g, float x, float y, float scale, uint32_t c243, int base = 0xb3);
    void ring(int g, float x, float y, float scale, uint32_t c243) { newCall(); strips(ringFont_, g, x, y, scale, c243); }
    float vectorWidth(const std::string& s, float scale) const;  // -2 * F_259a98
    void vectorText(const std::string& s, float x, float y, float scale, uint32_t c243, int base = 0xb3);
    void carBoxes(const CarSelect& c, float rx);
    void squeezed(int id, float x, float y, int column, int row, int height, uint32_t colour);  // F_24c688
    void say(int font, float x, float y, const std::string& s, int colour, int by);  // F_276548: of the table, `by` less
    void boxes(uint32_t c243, uint32_t c246);  // F_262140
    void gpBackground(int mark, int t);         // F_262248
    void gpClasses(const GrandPrix& g);
    void gpCard(const GrandPrix& g);
    void gpRounds(const GrandPrix& g);
    void newEntryHeading();       // F_2836b8
    void newEntryBand(int frame); // F_284920
    void okNo(bool yes);          // OK and NO, the dot before the one chosen (F_285548, F_284588)

    Renderer& r_;
    MenuArt art_;
    std::vector<Renderer::HudCorner> heldCorners_;
    struct Held { Renderer::HudPage page; size_t from; };
    std::vector<Held> held_;
    Figure figure_;                         // the main menu's
    std::vector<Figure::Point> figurePoints_;
    bool holding_ = false, newCall_ = false;
    const Disc* words_ = nullptr;           // the executable's words and tables
    const uint8_t* cells_ = nullptr;        // every font's sizes
    const uint8_t* sprites_ = nullptr;      // the original's table of pictures
    const uint8_t* courseTable_ = nullptr;  // each course's name, lengths
    std::vector<uint8_t> coursePictures_;   // bundle 681: each course's name, plan, view
    Page coursePage_;                       // two courses' pictures
    int slot_[2] = {-1, -1}, slotUsed_[2] = {0, 0}, slotClock_ = 0;
    int tiles_ = 0;                         // the frame SELECT GRAND PRIX's tiles turn by
    std::string title_, mainMenu_;
    std::vector<std::string> ticker_;
    float titleEnd_ = 0, labelEnd_ = 0;  // from the end of the words to the end of their plate
    float scaleX_ = 1, scaleY_ = 1, x_ = 0;
    const uint8_t* advances_ = nullptr;     // every font's steps
    const uint8_t* glyphSteps_ = nullptr;   // the information's letters'
    const uint8_t* logoSteps_ = nullptr;    // the team's name's
    std::vector<uint8_t> colours_, clips_, logoFont_, messages_, ringFont_;
    std::string guideWords_[4];             // ": Select", "Button : OK.", "Button : Cancel.", ": Next"
    std::string nameFormat_, numberFormat_, distanceWord_, kmWord_;
    Page picture_;
    int pictureClip_ = -1, pictureFrame_ = -1;
    bool pictureSwap_ = false;
    // The information's typing and the buttons' change, kept from frame to frame as the
    // original keeps them.
    int infoMessage_ = -1, infoPart_ = 0, infoPage_ = 0, infoShown_ = 0, infoSpeed_ = 11;
    bool infoAgain_ = false, infoMore_ = false;
    InfoData infoData_;
    std::vector<uint8_t> raceMessages_;     // a mode's own, one part
    int raceMessagesOf_ = -1;
    bool infoOfRace_ = false;
    std::vector<uint16_t> expand(const uint8_t* table, size_t size, int message, int page);
    int guideWanted_ = 0, guideShown_ = 0, guideStep_ = 9;
    struct LoadGlyph { int16_t u0, v0, uw, vh, px, py, delay; uint16_t x0, y0; };
    struct LoadKey { float sx, sy, span, time; };
    LoadGlyph loadGlyphs_[10]{};
    LoadKey loadKeys_[4]{};
    bool loadingReady_ = false;
};

}  // namespace rrv
