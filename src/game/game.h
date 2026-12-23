#pragma once
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "data/ambience.h"
#include "data/car.h"
#include "data/course.h"
#include "data/courseintro.h"
#include "data/disc.h"
#include "data/opening.h"
#include "data/road.h"
#include "data/showroom.h"
#include "game/boardclock.h"
#include "game/carsound.h"
#include "game/effects.h"
#include "game/hud.h"
#include "game/loader.h"
#include "game/menus.h"
#include "game/namcologo.h"
#include "game/opening.h"
#include "game/pause.h"
#include "game/replay.h"
#include "game/replayfile.h"
#include "game/rival.h"
#include "game/save.h"
#include "game/sequence.h"
#include "game/title.h"
#include "game/vehicle.h"
#include "render/renderer.h"

namespace rrv {

struct Input {
    Controls drive;
    // Pressed this frame:
    bool accept = false, back = false, start = false, camera = false, next = false, gearbox = false, left = false, right = false, up = false, down = false;
    // Held: for DESIGN's sliders, and GARAGE's view, nearer or farther and higher or lower.
    bool heldLeft = false, heldRight = false, heldUp = false, heldDown = false, nearer = false, farther = false, raise = false, lower = false;
    int key = -1;  // a button pressed, of Settings::Key: for CONTROLLER
};

class Game {
public:
    explicit Game(Renderer& r) : r_(r), display_(r), menus_(r) {}
    // `savePath` empty: nothing is kept between plays.
    bool open(const std::string& discPath, const std::string& savePath = {});
    const std::string& error() const { return error_; }

    bool select(int course, int car, int time = -1);  // loads and puts the car on the grid
    void setPattern(int p) { saved_.design.pattern = saved_.design.wheel = (p % 3 + 3) % 3; }
    // Straight to choosing the course and car of a time attack, past the menus before.
    void skipMenus();
    void skipBoot();
    void startNamcoLogo();
    void startOpening();
    void startTitle();
    void startIntro();
    // RIDGE CITY FM, as from its screen; below 0, its SELECT TIME OF DAY.
    void startRadio(int time, int course = -1) {
        if (time < 0) { toFmTime(); return; }
        fmTime_ = time;
        startFm(course);
    }
    bool loading() const { return state_ == Menu && screen_ == kLoading; }
    void stopLoading() { loader_.finish(); }  // the read open() began behind the logo
    void startEnding();
    void startAward(int mode, int which, int place, int round = -1);
    void setSong(int song) { song_ = song; }  // 0: the course's, 1 to 14, 15: none
    void update(const Input& in, float seconds);
    void draw();
    void drawFrame();  // all but BRIGHTNESS over it

    Camera camera() const;
    const Vehicle& vehicle() const { return v_; }
    const Road& road() const { return road_; }
    int lap() const { return lap_; }
    float lastLap() const { return last_; }
    bool racing() const { return state_ == Race; }
    bool replaying() const { return replay_; }
    const Effects& effects() const { return effects_; }
    bool manual() const { return manual_; }
    const Settings& settings() const { return saved_.settings; }
    bool driving() const { return state_ != Menu && state_ != Paused && !radio_ && !replay_; }
    // For the platform's two sound threads: one reads, one plays.
    Audio& audio() { return audio_; }
    bool showStats = false;
    static constexpr float kStep = Vehicle::kDt;

private:
    enum State { Menu, PreRace, Countdown, Race, Finished, Paused };
    // While in the menus: which. kModes is the original's SELECT GAME MODE (its factory
    // menu), kRaceModes its SELECT RACE MODE, kPickCourse Time Attack's SELECT COURSE; kSetup is
    // the car (and the course, when it was not chosen before).
    enum Screen { kNamcoLogo, kOpening, kTitle,
                  kTop, kModes, kRaceModes, kOptions, kMessage, kSetup, kGpSelect, kTaClass, kPickCourse, kTimeOfDay, kCarClass, kCarSelect, kCourseIntro, kDuelSelect,
                  kDifficulty, kSaveAsk, kSaveFiles, kEntry, kWelcome, kIntro, kEnding, kLoading, kFmTime, kReport,
                  // The factory's (factory.cpp), and what is won after a race.
                  kGarageList, kGarageView, kRecordView, kDesignList, kPaintShop, kNumberEntry, kAward,
                  kReplays,    // the replays kept (replays.cpp)
                  kResult,     // how the race went (result.cpp)
                  kPresent };  // the new car's and engine's presentation (present.cpp)
    // SELECT GAME MODE's choices, in the original's order.
    enum Factory { kRace, kDesign, kGarage, kRecord, kSave, kOption, kFactoryExit, kFactory_ };
    // The original's modes, in its order of SELECT RACE MODE (the PYLON CHALLENGE is not here).
    enum Mode { kGrandPrix, kDuel, kTimeAttack, kPylon, kFreeRun, kTrial, kPacMan, kModeExit, kModes_ };
    enum Option { kPadSetup, kSoundSetup, kBrightness, kRadio, kReplayFiles, kOptionExit, kOptions_ };
    void menu(const Input& in);
    void menuHud();
    void toScreen(Screen s);
    void toModes(Screen s);  // SELECT GAME MODE or SELECT RACE MODE, from its start
    void modesFrame();
    void narrationFrame();       // what those count each frame
    void toCourses(bool first);  // SELECT COURSE; `first`: at the first course
    void coursesFrame();     // what it does each frame
    void toGp();             // SELECT GRAND PRIX, from its start
    void gpFrame();          // what it does each frame
    void toTaClass();        // SELECT T.A. CLASS, from its start
    void taClassFrame();     // what it does each frame
    void toTimeOfDay();      // SELECT Time of Day, from its start
    void timeOfDayFrame();   // what it does each frame
    void toCarClass();       // SELECT Car Class, from its start
    void toDuel();           // SELECT DUEL, from its start
    void duelFrame();        // what it does each frame
    void carClassFrame();    // what it does each frame
    void toCarSelect();      // SELECT YOUR CAR: what it shows is read first, behind NOW LOADING
    void startCarSelect();   // then it comes in, from its start
    void carSelectFrame();   // what it does each frame
    // The car select's recording and its tune (0x1e2f060 counts the frames from the black's
    // first): counted through the car select and the course intro after it.
    void showroomFrame();
    void stopShowroom();     // F_29fc78: the recording ends; the count stops
    void toCourseIntro(int course, int time);  // the race's course and time of day, read before the race
    void courseIntroFrame();
    void startCountdown();
    int introDefaultBgm() const;
    int introDefaultSpline() const;
    int introLogoIndex() const;
    void raceCourse(int& course, int& time) const;  // the course and time the car is chosen for
    // ---- The factory's DESIGN, GARAGE and RECORD (factory.cpp) ----
    void toGarage(int at = 0);
    void garageFrame();
    void toGarageView(Menus::Show show, int cls = 0);  // what it shows is read first
    void garageViewFrame();
    void leaveView();
    void readStage();
    void readModel(int file, bool award, int slot);
    static int awardFile(bool trophy, int id);
    void toRecord();
    void recordFrame();
    void toDesign(int at = 0);
    void designFrame();
    void toNames();              // the team's and the driver's, on NEW ENTRY's letters
    void toPaintShop();          // CAR DESIGN: its car is read first
    void readPaintCar(std::function<void()> then);
    void paintShopCars();
    void paintShopFrame();
    void colourStep(const Input& in, bool there);
    void dressCar();             // the car shown, in the design as it stands
    void toNumber();
    void numberFrame();
    void toFactory(int at);      // SELECT GAME MODE, at one of its choices
    // Black in and out by 4 of 0x80 a frame (F_25a2d0, F_25a210) round a screen's own state.
    struct Fader {
        int state = 0, in = 0x80, out = 0, fade = 0x80;  // 0 coming in, 1 there, then going
        bool coming() {
            fade = 0;
            if (state) return false;
            fade = in -= 4;
            if (in <= 0) { in = 0x80; state = 1; }
            return true;
        }
        bool gone() { fade = out += 4; if (out < 0x80) return false; out = 0; return true; }
    };
    // What a race leaves in the team's books (factory.cpp), and the screens of what is won.
    void keepResult(bool finished);
    void pushPast(int kind, int sub, int result, int ms, int best);
    // The race's own result (result.cpp): F_26bf20 a Grand Prix's, F_26d6c0 a duel's, F_26f480
    // Time Attack's, F_2705a8 a free run's, F_271828 the 99 Trial's, F_272c78 PAC-MAN's.
    void keepTimes(bool finished);  // what it shows, as the race ends
    void toResult();
    void resultFrame();
    void resultState(int state);
    void resultHud();
    void resultReplay();            // REPLAY chosen
    void raceAgain();               // RETRY chosen
    void leaveResults();            // to what comes after, the race's cars let go
    void menuMusic();
    void toRaceModes();
    void withRivals(std::function<void()> then);
    int resultLetters(const Input& in);  // the ranking's name
    void nameRanks();
    Menus::Result rs_;
    enum { kRsRace, kRsQuit, kRsOver, kRsName, kRsRanks, kRsLost };
    int rsState_ = 0, rsPhase_ = 0;  // which of its steps (0x1e2f044); 0 coming in, 1 there, 2 going (0x1e2f068)
    int rsSplits_[3] = {}, rsRecord_[3] = {};  // the sectors of the race's best lap; the record's before it
    int rsHeldFor_ = 0;
    int rsAward_ = -1;               // the model of what was won, for each time it is shown
    bool rivalsUnloaded_ = false;    // the award has taken their place in the renderer
    // The finish's wait and the replay's two ends: the white over the last 120 of 240 frames
    // (F_2126a8), what lifts over the replay's first 120 and the black over its last (F_216628).
    int finishFrame_ = 0, replayIn_ = 0, replayOut_ = 0;
    bool replayFromBlack_ = false;
    void toAward(Screen next);   // the award, if any, the question, then `next`
    void toAwardAsk();
    void awardFrame();
    Camera stageCamera() const;
    void drawStage(const Camera& view);
    // ---- OPTION (options.cpp) ----
    void toOptions(int choice);  // its list, from its start
    void toOptionPage(int page);
    void fromOptionPage();
    void stepOptionCount(bool leaving);
    void optionsFrame();
    void drawOptions();
    void useSettings();
    void keepSettings();
    void stepSong(int by);
    bool songOpen() const;
    void introSong();
    int opPage_ = 0, opState_ = 0;  // of Menus::Options::Page; 0 coming in, 1 there, 2 and 3 leaving
    int opCount_ = 0, opFade_ = 0, opRow_ = 0, opRowCount_ = 0;
    bool opWaiting_ = false;
    Settings opWas_;               // as the screen found them
    int opSong_ = 0;
    Voice opVoice_;
    Input opKeys_;
    // ---- RIDGE CITY FM (fm.cpp): OPTIONS' screen 11 (F_291ef8), the rivals' own run (race
    // type 8, F_218fb0) and the DJ over it (F_2a5378) ----
    void toFmTime();          // SELECT TIME OF DAY, from its start
    void fmTimeFrame();       // what it does each frame
    void startFm(int course = -1);  // -1: one that has the time of day
    int pickFmCourse() const;
    bool readFmRivals(std::vector<uint8_t>& f);           // the run, read behind NOW LOADING
    void fmRun();             // then begun
    void fmFrame();           // the run's frame, after the cars
    void leaveFm();
    bool readFmSounds();
    void djFrame(const Input& in);  // F_2a5378
    int djShow(int want);     // F_2a4090
    int djProgram(int want);  // F_2a3a80
    void djPlay(int prog);    // F_2a3a48
    int djSkip(int by);       // F_2a3f00, F_2a3e88
    void djQuit();            // F_2a3750
    void djSay(int id);       // F_2a0170 (its third argument 1)
    void djPair(int bank);    // F_29fb80: a recording a side
    void djStop();            // F_29ffb8 and F_29fc78: what is said, the pair
    bool djTalking() const;
    bool djPairing() const;
    void djFade(int group, int level, int frames);  // F_294460
    void djLevels();          // the groups to the mixer, each frame
    void fmHud();
    void readShowroomCar(int item);  // its car in the paint chosen, by the loader
    // ---- Loading behind NOW LOADING (the original's, F_27ac28) ----
    // What select() reads, in two parts: from the disc (on the loading thread) and then put to
    // use (on the main thread, which alone gives the GPU what was read).
    struct CourseRead {
        int course = -1, time = -1;
        std::vector<uint8_t> line;
        Road road;
        Ambience ambience;
        ReplayCameras cameras;
        Course data;
        Page smoke, art;
        bool artRead = false;
    };
    // How a car of the player's is dressed (F_273d70): the team's design on the cars of the
    // first two classes, their own colours on the rest.
    struct Look {
        int model = -1, livery = 0, rims = 0, number = 99;
        std::array<uint8_t, 12> colours{};
        bool operator==(const Look& o) const {
            return model == o.model && livery == o.livery && rims == o.rims && number == o.number && colours == o.colours;
        }
        bool operator!=(const Look& o) const { return !(*this == o); }
    };
    Look lookOf(int car) const;
    std::string driverName() const;
    // Into the five best, if it is better than one of them: its place, 0 to 4; 5: none.
    int placeRank(SaveData::Rank (&r)[SaveData::kTop], int ms) const;
    void fillTeam();  // what a team starts with, where its save has none (F_27a354, F_279f20)
    struct CarRead {
        int car = -1;
        Look look;
        bool body = false, data = false;  // read: the car's body, its numbers, sound and meter
        Car c;
        std::vector<uint8_t> spec;
        Page meter, bar;
        bool meterRead = false;
    };
    struct RivalsRead {
        std::vector<Rival::Entry> entries;
        std::vector<int> grid, car;
        // Each different car once: how it looks, then the car, read one at a time (a car
        // decoded takes some 7 MB until the GPU has it, too much for thirteen at once).
        std::vector<Rival::Entry> looks;
        std::vector<Car> cars;
        uint32_t seed = 0;
    };
    // F_298ff0: the mode's narration (a bank from 270), bank 927 (from 300) and 8000-8014,
    // each one recording of its own file, picked at random from its takes.
    struct Stream { int type = 0, life = 0, gap = 0; };  // 0x310e10, per file from 1097
    struct RaceVoices {
        std::shared_ptr<Bank> banks[3];
        Stream streams[15];
    };
    struct IntroRead {
        CourseIntroData data;
        Page logo;
        bool ok = false, hasLogo = false;
    };
    bool readCourse(CourseRead& c, int course, int time, bool reverse);
    bool readWay(CourseRead& c, int course, int time, bool reverse);
    void useWay(CourseRead& c);
    void useCourse(CourseRead& c, bool pagesLater = false);  // later: by Renderer::addCoursePages
    bool readCar(CarRead& k, int car, const Look& look);
    bool useCar(CarRead& k);
    bool readRivals(RivalsRead& r);  // the table; then each of r.looks by readRivalCar
    bool readRivalCar(RivalsRead& r, size_t k);
    void useRivalCar(RivalsRead& r, size_t k);  // to the GPU, and what it holds let go
    void useRivals(RivalsRead& r);
    void loadCourseStep(int course, int time);  // adds the steps, when the course is another
    // The race, behind NOW LOADING: its course, the player's car and the rivals (with
    // `rivals`); then `then`, and the race begins (the radio's run is begun by `then`).
    void loadRaceThen(int course, int car, int time, bool rivals, std::function<void()> then);
    // The course introduction, then loadRaceThen() with these.
    void introThenRace(int course, int car, int time, bool rivals, std::function<void()> then);
    void toLoading(std::function<void()> then);
    void loadingFrame();
    static void strip(Car& c);  // what the GPU holds need not be kept twice
    std::vector<Mode> raceModes() const;  // those SELECT RACE MODE offers, EXIT last
    void toRaceMode(Mode mode);
    Mode raceMode() const;   // the one chosen in SELECT RACE MODE; kModeExit: its EXIT
    void notice(uint32_t words, Screen after);
    std::string songName() const;
    int laps() const { return mode_ == kFreeRun || mode_ == kTrial ? 99 : mode_ == kGrandPrix ? gpLaps_ : kRaceLaps; }
    // Races with rivals: the original's modes 0 (Grand Prix) and 4 (99 Trial) show the gaps
    // to them; 1 (Duel) and 5 (Pac-Man) only count down.
    bool showsGaps() const { return mode_ == kGrandPrix || mode_ == kTrial; }
    static constexpr int kRaceLaps = 3;
    void step(const Controls& c);
    void drive(const Controls& c, Vehicle::Phase phase);  // all the cars, a frame
    void resetRace(bool quiet = true);  // quiet: what is being said ends, and what waits to be is dropped
    void startReplay(bool again = false);  // `again`: from the result, out of black
    void startDrive();
    // music: switch to the menu tune. Loading a race keeps what plays (the car select's tune runs on into the course intro).
    void toMenu(bool music = true);
    // The echoes' depth the original asks for outside a race: from the title on (F_299738), and
    // while a race is read or the awards are shown (F_299ca0, F_299800).
    static constexpr int kMenuEcho = 0x3fff, kRaceEcho = 0x1fff;
    void echo(int depth);
    void playSong();
    enum Beep { kMove = 0, kBack = 1, kChoose = 2, kTick = 3, kType = 4, kErase = 5, kNotice = 6, kExtend = 7, kWhoosh = 8, kRound = 9, kPage = 10, kOpen = 11 };  // of the menus' bank
    void beep(Beep b, int volume = 65535, int pan = 64) { audio_.voices.play(beeps_, b, Mixer::kPlain, volume, pan, true); }
    // A sound by the id the game plays it by (F_29fb60): the menus' 0-11 above, the narration's
    // 550-565 (bank 981, from the first id its list names). 565 says "not available".
    enum { kRefused = 565 };
    void se(int id, int volume = 65535);
    // F_2a0170: narration, one at a time on its own handle; a new one ends the last, F_29ffb8
    // ends it.
    void voice(int id);
    void stopVoice() { audio_.voices.release(voice_); }
    // The race's narration goes through F_2a0170's queue: up to eight waiting, said in turn once
    // nothing is being said; a streamed one first waits its gap of quiet, and one that waits
    // too long is dropped (F_2a03b0, each frame).
    void say(int id);
    void sayFrame();
    void stepBoards();         // the course's boards, each frame (F_221570)
    void sayRace();            // what the race says each frame (F_212120, F_216cd0)
    void sayLap(int lap);      // on crossing the line (F_214d38)
    bool voiceOf(int id, std::shared_ptr<const Bank>& bank, int& wave) const;
    struct RaceVoices;
    void readRaceVoices(RaceVoices& v, int mode, int time, bool lastRace);
    bool lastGpRace() const;
    void useRaceVoices(RaceVoices& v);
    void hear();
    Camera viewFrom(Vec3 eye, Vec3 at, Vec3 up, float zoom) const;
    void drawHeadlights(const Camera& c);
    void follow();
    void lamps();
    void visibleBlocks();
    void hud();
    void raceHud();
    void clockSectors();
    int sectorEnd(int k) const;  // from the start line, cm: k = 0, 1
    void keep();          // the records and choices, into what a save writes (nothing is saved unasked)
    // The three save files, FILE 1 the one this game wrote before there were three.
    static constexpr int kSaveSlots = 3;
    SaveFile saveSlot(int k) const;
    void useSave(const SaveData& s);  // as loaded: the options, the difficulty, the records
    void discRecords();               // the records back to the disc's
    void toDifficulty(int at = 1);
    void difficultyFrame();
    void toIntro();
    void toEnding();
    void sequenceFrame();
    void leaveSequence();
    void toEntry(int state);
    void entryFrame();
    int nameKeys(const Input& in);
    void toWelcome();
    void welcomeFrame();
    void toReport();
    void reportScreen();
    void reportFrame();
    Menus::Team team() const;
    void countDriven();  // F_24d458 as a race is left
    void toSaveAsk();
    void saveAskFrame();
    // The cubes behind the save files (savecubes.cpp).
    static constexpr int kCardCreate = 20;  // the information as room on the card is asked about
    void readCubes();
    void turnCubes();
    void drawCubes();
    bool filesShown() const;
    float cubeSpin_ = 0, cubeAt_[2][3] = {{0.2532f, 2.88f, -2.53f}, {0.2532f, 2.88f, -2.53f}};  // loading's, saving's
    void toSaveFiles(bool load, Screen back, Screen done);
    void saveFilesFrame();
    void readSlots();
    void leaveTo(Screen s);
    bool restore();       // the saved course and car
    void applySave();     // over the disc's records
    int carGrade() const { return carId_ < 18 ? carId_ % 3 : 2; }
    int recordClass() const { return mode_ == kTimeAttack && taClassChosen_ ? taClass_ : carGrade(); }

    // ---- The Grand Prix, from the executable's tables ----
    struct GpRace { int course = 0, time = 0, qualify = 0; };
    bool gpTables();                  // false: this disc keeps them elsewhere
    int gpRaces(int gp) const;
    bool gpPlayable(int gp) const;
    bool backwards() const;  // whether the race chosen runs its course backwards
    bool startGp();                   // its first race
    bool loadRace(bool drive = true);  // the course and rivals of race gpRace_
    bool loadRivals();
    void newSeeds();
    void stepRivals(Vehicle::Phase phase);
    void rank();
    void clockGaps();
    void countSections();
    int gapMs(int frames);
    // The places that end each section, as distances in the race. `at` is the original's
    // record of each line (from 0x1dbf224): 0 while no car has passed it; above 0, the frame
    // the last rival passed; below 0, minus the frame the player passed, while no rival has since.
    struct Gate { int distCm = 0, at = 0; };
    std::vector<Gate> gates_;
    std::vector<int> nextGate_;  // per car, the player first
    int gapMs_ = 0, leadMs_ = 0;  // behind the car that passed last; leading, ahead of the next
    uint32_t gapSeed_ = 0;        // for the thousandths the original makes up
    std::string name_;           // the player's: the original's own when none was entered
    void lampsOf(const Vehicle& v, bool folds, int grade, float* lamps, float& popup) const;
    CarPose poseOf(const Vehicle& v, int model, const float* lamps, float popup) const;
    void drawRivals(const Camera& view);
    static constexpr int kGps = 6, kGpRaces = 4, kRivals = 13;
    // RIDGE CITY FM's run: course 2 (F_213c20), its rivals' table 35 + course + 104 (F_21a3b0).
    static constexpr int kFmCourse = 2, kFmRivals = 104 + 35, kFmCars = 11;
    GpRace gpRace_[kGps][kGpRaces];
    // The tables' seventh row (courses and times only): EXTRA's first three GPs' once five are
    // won in turn (F_281f58, F_262508: row 6 when 0x1e2b9be >= 5 and 0 < GP < 4).
    GpRace gpLate_[kGpRaces];
    int gpRow(int gp) const { return saved_.gpProgress >= 5 && gp > 0 && gp < 4 ? 6 : gp; }
    const GpRace& gpRound(int gp, int k) const { return gpRow(gp) == 6 ? gpLate_[k] : gpRace_[gp][k]; }
    int gpLapTable_[kGps] = {};
    bool gpRead_ = false;
    int gp_ = 0, gpAt_ = 0, gpLaps_ = 3;
    // The career's difficulty (the original's 0x1e2b9bd): 0 EASY, 1 NORMAL, 2 HARD, chosen at
    // NEW ENTRY and kept in its save. It names the GPs and picks their logos and messages.
    int difficulty_ = 0;
    int place_ = 0, finishPlace_ = 0, gridFrame_ = 0;
    enum GpResult { kGpRacing, kGpNext, kGpOut, kGpWon } gpResult_ = kGpRacing;
    std::vector<Rival> rivals_;
    std::vector<Car> rivalCars_;      // each different car once; in the renderer from slot 1
    std::vector<int> rivalCar_;       // per rival: which of them
    std::vector<std::vector<float>> rivalLamps_;
    std::vector<float> rivalPopup_;
    std::vector<uint32_t> seeds_;     // per rival, kept for the replay
    std::vector<Rival::Entry> entries_;
    std::vector<Neighbours> near_;
    void afterRace();
    uint32_t seedFrom_ = 0x1234;      // the original's second random sequence

    Renderer& r_;
    Hud display_;
    Menus menus_;
    std::shared_ptr<OpeningData> openingData_;
    std::unique_ptr<NamcoLogo> namcoLogo_;
    // The logo's sound (bank 931): one recording a side, played as F_2b57a8 does.
    std::shared_ptr<const Bank> logoSound_;
    Voice logoVoices_[2];
    uint64_t logoHeard_ = 0;  // the sound thread's count of frames as the logo began
    // Made ready behind the logo, begun once all of it is on the GPU (black until then).
    std::unique_ptr<OpeningSequence> opening_;
    void prepareOpening();
    void openingFrame();
    std::unique_ptr<TitleScreen> title_;
    std::unique_ptr<IntroSequence> intro_;
    std::unique_ptr<EndingSequence> ending_;
    // forMenus: the boot is over for good, and the opening's data (some 45 MB) is let go.
    void leaveBoot(bool forMenus = false);
    Screen screen_ = kTop, after_ = kTop;
    Mode mode_ = kTimeAttack;
    int screenFrame_ = 0, topChoice_ = 0, optionChoice_ = 0;
    // The two mode screens, as the original keeps them: the choice; 0 while coming in, then 1;
    // frames since the choice's picture began (to 119); the black over SELECT GAME MODE as it
    // comes in; frames in the menus, for the tiles behind.
    int modeChoice_ = 0, modeState_ = 0, modeCounter_ = 0, modeFade_ = 0, menuFrame_ = 0;
    int modeOut_ = 0;  // SELECT RACE MODE's black while it goes, once a mode is taken
    // The main menu's figure: which motion (as many frames as the menus have been up, by five,
    // when it comes up: 0x1e2f054, 2 the first time) and its frame.
    int figureClock_ = 2, figureMotion_ = 2, figureFrame_ = 0;
    Screen optionsFrom_ = kTop;  // where the options go back to
    // SELECT COURSE, as the original keeps it (0x1e2f040): 0 coming in, 1 choosing, 2 chosen,
    // 3 going back; the course chosen in the list and the one before; the page of information
    // and the one before; frames since each changed; the black coming in from 0x80 and going
    // out from 0 (0x332688, 0x332684), and as it is shown. The list: every course the right
    // way round, which the original offers once all are won.
    int pickState_ = 0, pickAt_ = 0, pickWas_ = 0, pickPage_ = 0, pickPageWas_ = 0, pickCount_ = 0, pickPageCount_ = 0;
    int pickIn_ = 0x80, pickOut_ = 0, pickFade_ = 0x80;
    std::vector<int> pickList_ = {0, 1, 2, 3, 4, 5, 6};
    Input pickKeys_;            // pressed since its last frame
    // SELECT GRAND PRIX, as the original keeps it (0x1e2f040): 0 the classes, 1 one taken, 2
    // its GP, 3 that taken, 4 its rounds, 5 those taken; its count of frames on each; frames
    // since the choice moved; since the rounds were taken; the class and EXTRA's series chosen;
    // 0 while its black lifts by 4 of 0x80 a frame (0x332688), 1, 2 while it falls again
    // (0x332684); the information's message. Kept from one time to the next, as the original
    // keeps them: the way EXTRA's series last turned (0x3327a8) and the frames since, from
    // which its message is shown again (0x3327ac).
    int gpState_ = 0, gpCount_ = 0, gpMoved_ = 0, gpOut_ = 0, gpClass_ = 0, gpSeries_ = 0;
    int gpFadeState_ = 0, gpIn_ = 0x80, gpGoing_ = 0, gpInfo_ = 0;
    int gpDir_ = 1, gpTimer_ = 0;
    static constexpr int kGpClasses = 2;  // after STANDARD
    Input gpKeys_;
    Menus::GrandPrix gpView_;
    // Time Attack's SELECT T.A. CLASS (F_2827f8 state 0, F_280840): 0 fading in, 1 choosing,
    // 2 fading out to SELECT COURSE.
    int taState_ = 0, taCount_ = 0, taMoved_ = 0, taClass_ = 0;
    int taIn_ = 0x80, taOut_ = 0, taFade_ = 0x80, taInfo_ = 2;
    bool taClassChosen_ = false;
    static constexpr int kTaClasses = 3;  // STANDARD, EXTRA, DUEL
    Input taKeys_;
    // Free Run's SELECT Time of Day (F_279a90) and SELECT Car Class (F_2806e8).
    int todState_ = 0, todAt_ = 0, todWas_ = 0, todCount_ = 0, todIn_ = 0x80, todOut_ = 0, todFade_ = 0x80;
    Input todKeys_;
    int ccState_ = 0, ccClass_ = 0, ccWas_ = 0, ccCount_ = 20, ccIn_ = 0x80, ccOut_ = 0, ccFade_ = 0x80, freeClass_ = 0;
    int ccClasses_ = kTaClasses;  // the original's F_2806e8 is given how many: Duel's two
    Input ccKeys_;
    // DUEL's SELECT DUEL (F_27f8e8, drawn by F_27fc00): 0 fading in, 1 choosing, 2 fading out to
    // the race, 3 back. duel_: the original's duel number, 0..3 against one car, 4 BATTLE ROYAL.
    std::vector<int> dsList_;  // the duels open
    int dsState_ = 0, dsAt_ = 0, dsWas_ = 0, dsCount_ = 18, dsIn_ = 0x80, dsOut_ = 0, dsFade_ = 0x80;
    int duel_ = 0, duelClass_ = 0;
    Input dsKeys_;
    std::vector<int> rivalGrid_;  // each rival's place on the grid, from the front
    // The race's time limit (F_213d60, F_2149e8, F_212120), in every race but a free run:
    // timeLeft_ the frames left (0x1dbf254; -1: none). 99 Trial and Grand Prix 2 add a time at
    // each line from a table (file 245 or 244, at timeFrom_): timeCount_ of them (0: none, the
    // original's flag 0x1dbe534), timeAt_ the next (0x1dbf25c). timeShown_ in milliseconds
    // (0x1dbf258); timeUpFrame_ frames since the time ran out (-1: it has not). The others show
    // COUNTDOWN TO GAME OVER in the last minute: overFrame_ its count (0x1dbf260), overShown_
    // the count it is drawn at this frame (-1: not drawn).
    std::vector<uint8_t> timeFile_;
    int timeFileNo_ = -1;
    size_t timeFrom_ = 0;
    int timeLeft_ = -1, timeCount_ = 0, timeAt_ = 0, timeShown_ = 0, timeUpFrame_ = -1, overFrame_ = 0, overShown_ = -1;
    void clockTime();
    void countOver();
    bool pickChosen_ = false;   // the car is then chosen for the course chosen there
    // SELECT YOUR CAR: showroom cars, engine slots, camera and state machine.
    struct ShowroomItem { int carId[2] = {}; int engines = 1; };
    std::vector<ShowroomItem> carList() const;  // the cars SELECT YOUR CAR offers, of those the team has
    bool hasCar(int off) const;  // one of the six of a grade had everywhere (F_2751a8)
    void openSecondEngines();
    // The new car's and engine's presentation (present.cpp; issue #57).
    struct Shot { int frames = 0, advance = 0; float from[25] = {}, to[25] = {}; };  // 240 bytes on the disc
    // The eye's distance and turn, the thing's place and turn, and its light's place, turn and
    // size (the shot's fifth and sixth vectors and its last number).
    struct ShotAt { Vec3 offset, look, at, turn, lightAt, lightTurn; float lightSize = 1; };
    struct Cue { int frame; uint8_t lamp, how; };
    // 0x1ddf730's: the head lamps (1 dipped, 2 full), brake and the third; their light (of 255),
    // and the full beam's length.
    struct PresentLamps { int head = 0, brake = 0, aux = 0, hi = 0, lo = 0, tail = 0, stop = 0, night = 0; float beam = 0; };
    struct Present {
        int car = 0, body = 0, engine = 0;
        bool engineOnly = false, carRead = false, engineRead = false;
        float midZ = 0;
        std::vector<Shot> carShots, engineShots;
        std::vector<Cue> cues;
        uint8_t lampStart[3] = {};
        std::shared_ptr<const Bank> bank;
        int part = 0, frame = 0, shown = 0;  // 1 the car, 2 the engine, 3 after; 0x1e2f05c
        int faded = 0, in = 128, out = 0, fadeIn = 0, fadeOut = 0, after = 0;
        bool saidMore = false;
        PresentLamps lamps;
        // GARAGE's PRESS START FOR DEMO (F_27ac28 states 20-27): one part only, no words, the
        // car or engine GARAGE has read, then back to its view.
        bool demo = false;
        int carSlot = 16, engineSlot = 0;
    };
    Present present_;
    // F_27ac28's demo states as GARAGE's view stays: 20 the car's shots being read, 24 the
    // engine's tune held, 25 its shots being read; 0 none. `garageTune_` counts up to the
    // menus' tune coming back (0x1e2f0a0 from -120).
    int garageDemo_ = 0, garageDemoCount_ = 0, garageTune_ = 0;
    void toGarageDemo();
    void garageDemoFrame();
    void backFromDemo();
    void tuneAfterDemo();
    void takeCarShots(const std::vector<uint8_t>& shots);
    static std::vector<Shot> readShots(const std::vector<uint8_t>& f);
    static ShotAt shotAt(const Shot& s, int t);
    Camera shotCamera(const ShotAt& a) const;
    static Mat4 shotLight(const ShotAt& a);
    void presentFlares(const Camera& c, const Mat4& world, const Mat3& toWorld, int car, float full);
    void readPresent();
    int presentLength() const;
    void presentSay(int id);
    void presentMusic();
    void toPresent();
    void presentLamps();
    void presentShots(int t, int& cur, int& curAt, int& next, int& nextAt, float& alpha) const;
    void presentFrame();
    void drawPresentCar(const ShotAt& a);
    void drawPresent();
    // Each car of the screen, read before it comes in and again when the paint changes; in the
    // renderer from kShowroomSlot (after the rivals'), its engines from 0, two to a car.
    struct ShowroomCar { Car car; Look look; float wheelY = 0, midZ = 0; };
    enum CsFade { kCsIntro, kCsLive, kCsFadeConfirm, kCsConfirmIn, kCsConfirmLive, kCsFadeTrans, kCsTransIn, kCsFadeRace, kCsFadeBack };
    static constexpr int kShowroomSlot = 16;
    ShowroomArt showroom_;
    bool showroomLoaded_ = false;
    std::vector<ShowroomItem> carItems_;
    std::vector<ShowroomCar> showroomCars_;
    int csPhase_ = 0, csCount_ = 0, csConfirmCount_ = 0, csAt_ = 0, csEngAt_ = 0, csTransAnim_ = 0;
    CsFade csFadeState_ = kCsIntro;
    int modeRefused_ = 0, modeRefusedFor_ = 0;  // SELECT RACE MODE's message for a mode refused (F_2751a8: 39, 49), and its frames
    int csFade_ = 128, csSceneFade_ = 128, csOut_ = 0, csInfo_ = 63, csGuide_ = 1, pendingCourse_ = 0, pendingTime_ = 0;
    float csCamZ_ = -1800, csCamPitch_ = -kPi * 0.5f, csCamDistOff_ = -73.6f;
    Input csKeys_;
    CourseIntroData courseIntro_;
    int ciFrame_ = 0, ciSpline_ = 0, ciBgm_ = 2, ciBgmWas_ = 2, ciBgmCount_ = 12, ciBgmBar_ = 0, ciFade_ = 0;
    bool ciStarting_ = false, ciHasLogo_ = false, ciReverse_ = false;
    int ciCourse_ = 0, ciTime_ = 0;  // the course introduced (not yet read for the race)
    std::function<void()> afterIntro_;  // what follows the introduction: the race's loading
    Input ciKeys_;
    int preRaceFrame_ = 0, preRaceWhite_ = 0, preRaceAudioTimer_ = 0;
    bool preRaceSkipping_ = false, cameFromPreRace_ = false;
    uint32_t notice_ = 0;  // the executable's words shown by kMessage
    bool saveFailed_ = false;  // after a race: said when back in the menus
    int records_[3][7] = {}, fastest_[3][7][3] = {};  // since the game was started
    bool recordsRead_ = false;
    std::string savePath_;  // FILE 1's; empty: nothing is kept between plays
    bool teamReady_ = false;  // a team entered or loaded: CONTINUE can be taken
    int lastSlot_ = 0;
    // NEW ENTRY's SELECT DIFFICULTY, as F_285390 keeps it (0x1e2f040): 0 coming in, 1 choosing,
    // 2 taken, 3 left; frames on it (+1c); since the choice moved (+20); the choice and the
    // one before (0 HARD, 1 NORMAL, 2 EASY); the black; the information's message (+3c).
    int dfState_ = 0, dfCount_ = 0, dfAnim_ = 18, dfAt_ = 1, dfWas_ = 1, dfIn_ = 0x80, dfOut_ = 0, dfFade_ = 0, dfInfo_ = 5;
    // NEW ENTRY's screen 19 (F_285548): the view with its step, the names' letters typed so far
    // (0x1e2f060), the black coming in or going out, and the names as they were before.
    Menus::Entry en_;
    int enLen_ = 0, enIn_ = 0, enOut_ = 0, enFade_ = 0, enNext_ = 0;
    std::string driver_;  // the driver's name, as the team's is name_
    int teamPaint_ = 0;   // TYPE A to D (0x1e2ba2a)
    bool teamEntered_ = false;  // name_ was entered, not the original's own
    std::string enTeamWas_, enDriverWas_;
    // The WELCOME after NEW ENTRY (screen 20, state 10; F_24dd80): frames on it, the black.
    int wcFrame_ = 0, wcOut_ = 0;
    bool wcLeaving_ = false;
    // STATUS REPORT (screen 20, states 3 to 5; F_24fc3c): its state, frames drawn (0x1e2f058),
    // the black lifting (F_25a2d0's 0x332688), the talk begun (0x1e2f068), which line is told
    // (0x1e2f064: -3 to -1 the team, then the events from 1), the message (0x1e2f07c), the
    // event (0x1e2f080) and the page (0x1e2f274).
    int rpState_ = 3, rpCount_ = 0, rpFade_ = 128, rpDrawFade_ = 0, rpAt_ = 0, rpMessage_ = 1, rpEvent_ = 0, rpPage_ = 0;
    bool rpTalking_ = false;
    bool drivenCounted_ = true;  // this race's distance added to the team's
    // SAVE DATA?: 0 coming in, 1 choosing, 2 OK, 3 NO.
    int saState_ = 0, saIn_ = 0x80, saOut_ = 0, saFade_ = 0;
    bool saYes_ = true;
    // SELECT SAVE / LOAD FILE: 0 coming in, 1 choosing, 2 asked to save over it, 3 saving or
    // loading, 4 done, 5 going back, 6 going on.
    // 7 asked to make room on the card for this game, 8 making it.
    int sfPrompt_ = 0;
    int sfState_ = 0, sfAt_ = 0, sfCount_ = 18, sfIn_ = 0x80, sfOut_ = 0, sfFade_ = 0, sfTimer_ = 0, sfInfo_ = 0, sfAsk_ = -1;
    bool sfLoad_ = false, sfOk_ = false;
    Screen sfBack_ = kTop, sfDone_ = kTop;
    Menus::SaveFiles::File slots_[kSaveSlots];
    // The factory's lists, RECORD, DESIGN.
    Fader fa_;
    Menus::FactoryList list_;
    std::vector<int> recordPages_;
    Menus::Record rec_;
    Menus::Design ds_;
    TeamDesign designWas_, designStep_;     // as it was on coming in, and on opening a panel
    int dsPaintWas_ = 0, dsPaint_ = 0;
    Menus::Number num_;
    // CAR DESIGN's car in its three patterns, and what repaints them.
    struct PaintCar { Car car; Car::Repaint body, frame; float midZ = 0; };
    std::shared_ptr<PaintCar> paintCars_[3];
    int paintCar_ = 0;              // its place in ds_.cars
    int dressed_ = -1;              // the livery and wheels the renderer has, 3 to a livery
    std::array<uint8_t, 12> dressedIn_{};
    Page painted_[2];
    // What was won, as it comes.
    int awCount_ = 0, awFrom_ = 150, awTurn_ = 0;
    float awY_ = 0, awScale_ = 0, awBack_ = -77.6f;
    bool awModel_ = false, awTrophy_ = false;
    int awFile_ = -1;               // its model's file, -1: nothing won
    int gpRanks_[4] = {};           // of the series' races, from 0; 14 the time ran out
    std::string awSubtitle_;
    std::shared_ptr<const Bank> awardBank_;  // sound 705's
    Voice awardVoice_;
    Screen awNext_ = kModes;
    Menus::Award aw_;
    // GARAGE's views: what stands in the row, the one looked at and the one before.
    Menus::Show show_ = Menus::kShowCar;
    std::vector<int> showing_, showSlot_;  // and which of the renderer's engines each is
    int showAt_ = 0, showWas_ = 0, showCount_ = 0;
    float showX_ = 0, showZoom_ = 0, showTilt_ = 0;
    bool ccGarage_ = false, loadPlain_ = false;
    Input nkKeys_;  // pressed since the last frame, for the three screens above
    SaveData saved_;
    bool savedRead_ = false;
    int lapMs_[3] = {-1, -1, -1}, sectorMs_[3] = {}, sectorAt_ = 0, sectorFrom_ = 0;
    Hud::Sector sector_;
    int sectorFrame_ = -1, leadFrame_ = -1, wrongFrame_ = -1, countdownFrame_ = 0, replayFrame_ = 0;
    Disc disc_;
    Audio audio_;
    CarSound sound_;
    std::shared_ptr<const Bank> beeps_;
    std::shared_ptr<const Bank> narration_;  // bank 981
    std::shared_ptr<const Bank> showroomBanks_[2];  // banks 987 and 989: sounds 650 and 700, a side each
    Voice voice_, showroomSound_[2];
    int showroomCount_ = 0;     // 0x1e2f060
    bool showroomOn_ = false;
    std::shared_ptr<const Bank> raceVoices_[3];  // the mode's, 927's, the streamed
    Stream streams_[15];
    struct Said { int id = 0, age = 0; };
    std::vector<Said> said_;
    int quiet_ = 0;        // frames since anything was said (0x3334ec)
    int countSaid_ = 0;    // the countdown's next (0x332660)
    int raceFrame_ = 0;    // frames since the start
    bool nearSaid_[2] = {};  // 0x1dbf380 and 0x1dbf384: second on the last lap, third, near the car ahead
    int placeWas_ = 0;     // the place a frame before (c68)
    int liveFrame_ = 0;    // frames of the race, counted on through the countdown and the finish (0x1dbf1c8)
    int wrongCount_ = 0;   // 0x1dbf374: frames the player has gone the wrong way (F_204170)
    bool wrongSaid_ = false;  // 0x1dbf37c: 8001 said last, so 8002 next
    int corner_ = 0, cornerFrom_ = 0;  // 0x1dbf398, 0x1dbf39c: the corner (1-4) being timed, and since when
    int halfSaid_ = 0;     // 0x1dbf38c: 1 once 8014 is said (half way round the first lap), 2 once 8013
    bool homeSaid_ = false;  // 0x1dbf388: 313, the last lap's end near
    int samePlace_ = 0;    // 0x1dbf390: frames in one place, within one part of the lap
    int section_ = 0, sectionWas_ = 0, sectionLap_ = 0;  // car 208 and 210: the lap's lines passed (F_214790)
    bool passed(const Vehicle& v, int at) const;  // F_2138f8
    int lapsDone() const;                         // car 218
    void sayPlaces();
    void sayHome();
    void sayWrongWay();
    void sayCorners();
    void passSections();
    int voiceAt_ = -1;  // the menus' count of frames to a mode's narration (0x1e2f058); -1: none to come
    int song_ = 0;        // 0: the course's own, then the disc's fourteen, then none
    float fade_ = 1;      // of everything, around the start and the finish
    int hearView_ = -1;
    Course course_;
    BoardClock boards_;
    Road road_;
    Ambience ambience_;
    Car car_;
    Look look_;  // as car_ was read
    std::vector<uint8_t> line_;  // the course's line bundle
    float lamps_[kLamps] = {}, popup_ = 0;
    int frame_ = 0;
    CarSpec spec_;
    Vehicle v_;
    std::string error_;
    State state_ = Menu, resume_ = Race;
    int courseId_ = -1, courseTime_ = -1, carId_ = -1, model_ = -1, lap_ = 0, cam_ = 0, shift_ = 0;
    bool manual_ = false, go_ = false;
    float acc_ = 0, time_ = 0, last_ = 0, best_ = 0, total_ = 0, countdown_ = 0, orbit_ = 0, fps_ = 60;
    Vec3 view_;       // the following camera's pitch and yaw, on the disc's axes
    float reach_ = 0; // how far it stays behind the car
    Effects effects_;
    ReplayCameras cameras_;
    // The drive is repeated from what the driver did: the car's calculations always come
    // out the same, from the cars as they stood when the countdown began (the course's
    // introduction runs the grid's frames before it, revving the rivals and drawing on
    // their random sequences).
    std::vector<Controls> record_;
    struct Grid { Vehicle car; std::vector<Rival> rivals; int frame = 0; } replayGrid_;
    size_t replayAt_ = 0;
    bool replay_ = false;
    // ---- Replays kept in files (replays.cpp) ----
    static constexpr int kReplaySlots = Menus::Replays::kFiles;
    ReplayFile replaySlot(int k) const;
    void tapeStart();
    void tapeEnd();
    void saveReplay();
    std::string replayNote() const;  // what the replay's lower band says of saving it
    void toReplays(int at = 0);
    void readReplays();
    void replaysFrame();
    void leaveReplays();
    void watchReplay(int slot);
    void watchGrid(std::shared_ptr<ReplayData> d);
    void stopWatching(bool failed = false);
    int gridSteps_ = 0;       // frames run on the grid since the race was set up, before its countdown
    ReplayData tape_;         // the last race driven, but for its controls (record_)
    int tapeSlot_ = -1;       // the file it was saved in
    int tapeFull_ = -1;       // no file empty: the one to be replaced if asked for again
    bool tapeFailed_ = false;
    Menus::Replays rv_;
    // Watching one: how its car is dressed, and what is put back after. `watched_`: the course
    // and car read are a replay's, not the player's own (home_).
    bool watching_ = false, watched_ = false;
    Look watchLook_;
    struct Home { int course = 0, time = 0, car = 0; } home_;
    struct Was {
        Mode mode = kTimeAttack;
        int gp = 0, gpAt = 0, gpLaps = 3, duel = 0, taClass = 0, difficulty = 0, song = 0, finishPlace = 0;
        bool taClassChosen = false, manual = false;
        GpResult gpResult = kGpRacing;
    } was_;
    int replayView_ = 0;                // 0, 1: the original's cameras, 2: behind the car
    float result_ = 0;                  // the race's time
    std::vector<uint16_t> blocks_;
    std::vector<uint8_t> mark_;
    // RIDGE CITY FM. The original's names are kept by each.
    struct Dj {
        int frames = 0;       // 0x332d08
        int state = 0;        // 0x332d28: 0 begin, 10 on, 20 gone
        int show = 3;         // 0x332cb8: the show's state (F_2a4090's table 0x32ddc0)
        int prog = -1;        // 0x332cbc: the program on, -1 none
        int step = 0;         // 0x332cd8: its state (F_2a3a80's table 0x32dc30)
        int count = 0;        // 0x332ce0: frames in that state
        int talks = 0;        // 0x332ce4: talks left in the program
        int bye = 0;          // 0x332cc4: which of the three between programs comes next
        int wait = 0;         // 0x332d04: frames in the show's states 7 to 9
        bool repeat = false;  // 0x332cdc
        bool on = false;      // 0x332cec: the words drawn at all
        bool shown = true;    // 0x332cc0: the words over the race
        int fade = 0, fadeBy = 0, panel = 0;  // 0x332cf4 (to 60), 0x332cf8, 0x332cf0 (to 15)
        bool fadeWords = false;               // 0x332ce8: the words with that fade too
        int arrow[2] = {}, arrowBy[2] = {};   // 0x332d18, 0x332d20: the arrows' swell
        uint8_t order[2][15] = {};            // 0x1da79b0 (14), 0x1da79c0 (15): shuffled
        int orderAt[2] = {};
        int out = -1;         // 0x1dbe2410: frames to leaving, once over
    };
    struct DjGroup { float level = 0, from = 0, to = 0; int frames = 0, at = 0; };
    Dj dj_;
    int djWant_ = 0;          // 0x332d2c: the program asked for (kept from one show to the next)
    DjGroup djGroups_[3];     // 0x1d72350: 0 the cars, 1 the talk, 2 the music
    // The music's group in a race, as a share of its own level: lowered under the big words
    // (F_29fcb0) and let go near the end of a GP's last race (F_298b38(2, 420)).
    DjGroup raceMusic_{1, 1, 1, 0, 0};
    bool musicOut_ = false;   // 0x332c70: let go; nothing lowers or raises it then
    int lastSaid_ = -1;       // 0x3334e8: the id last said
    void stepRaceMusic();
    void fadeRaceMusic(float level, int frames);  // F_294460 on it: over frames + 1
    std::shared_ptr<const Bank> djBanks_[5];  // 50, 51 (the time's), 52-55, 56-59, 8015-8084
    Voice djVoice_, djPairVoice_[2];
    bool radio_ = false;      // the run is the radio's
    int fmTime_ = 0, fmMode_ = 0;  // the time chosen (0x1e2f06c); the mode it was before
    int fmState_ = 0, fmCount_ = 0, fmFade_ = 0, fmIn_ = 0, fmPressed_ = -1;
    int fmCourse_ = -1;  // the run's, and the last one's until the next
    int fmFrom_ = -1;    // the player's own course, kept in the save till a race is read
    int fmHeld_ = 0;     // frames the car has been followed
    int fmCar_ = 0;                          // the rival the camera and the ear follow (this port's own)
    std::vector<CarSound::Engine> fmEngines_;  // the rivals'
    void fmFollow(int car);
    Input fmKeys_;            // pressed since the last frame
    // The pause (F_25ce70) and the keys for its next frame; a Grand Prix's chances left
    // ([0x1e2b980]: 3 as one starts, one fewer for each retire), every lap's time so far.
    Pause pause_;
    Input pauseKeys_;
    int chances_ = 3;
    std::vector<int> lapLog_;
    int originalMode() const;
    void openPause();
    void stepPause();
    // NOW LOADING: its frames (the original's 0x1e2f054), for the turning mark; what follows.
    // Last, so that a step still reading is waited for before anything it uses goes.
    int loadCount_ = 0;
    std::function<void()> loaded_;
    Loader loader_;
};

}  // namespace rrv
