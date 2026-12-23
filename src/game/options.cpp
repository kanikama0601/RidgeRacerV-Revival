// OPTION (F_290750 its list, F_2914e0 SOUND SETUP, F_291ba0 BRIGHTNESS), with what a Vita has
// to set in place of the second pad and the television's picture. RIDGE CITY FM's time of
// day is one of its screens; what follows it is in fm.cpp.
#include <algorithm>
#include <cstdio>

#include "game/game.h"

namespace rrv {
namespace {
constexpr int kPadRows = Settings::kActions + 2, kSoundRows = 5;
const char* const kKeyNames[Settings::kKeys] = {"CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "L", "R", "UP", "DOWN", "R STICK UP", "R STICK DOWN"};
const char* const kActionNames[Settings::kActions] = {"ACCELERATION", "BRAKE", "SHIFT UP", "SHIFT DOWN", "CHANGE VIEW"};
}  // namespace

// What is set, to what plays it.
void Game::useSettings() {
    const Settings& s = saved_.settings;
    audio_.music.setGain(s.gain(Settings::kBgm));
    audio_.voices.setGain(s.gain(Settings::kSe), s.gain(Settings::kVoice));
    audio_.mono = s.mono != 0;
}

// The file in use is given what is set now, and nothing else of this play.
void Game::keepSettings() {
    if (savePath_.empty() || lastSlot_ < 0) return;
    const SaveFile f = saveSlot(lastSlot_);
    SaveData d;
    if (!f.load(d)) return;  // none yet: with the first SAVE
    d.settings = saved_.settings;
    d.song = song_;
    d.manual = manual_;
    f.save(d);
}

void Game::toOptions(int choice) {
    toScreen(kOptions);
    optionChoice_ = choice;
    opPage_ = Menus::Options::kList;
    opCount_ = 0;
    opState_ = 0;
    opFade_ = 0x80;
    opKeys_ = {};
    menus_.resetPanel();
}

// One of the list's own screens, over which its name has gone up.
void Game::toOptionPage(int page) {
    opPage_ = page;
    opState_ = 0;
    opFade_ = 0x80;
    opRow_ = opRowCount_ = 0;
    opWaiting_ = false;
    opWas_ = saved_.settings;
    opSong_ = song_;
}

// Back to the list, its lines and mark already there.
void Game::fromOptionPage() {
    const int choice = optionChoice_;
    toScreen(kOptions);
    optionChoice_ = choice;
    opPage_ = Menus::Options::kList;
    opState_ = 1;
    opFade_ = 0;
    opCount_ = 60;
    opKeys_ = {};
}

// F_2902f8's count: the lines come in by 60; from 100 to 130 the choice goes up, and as a
// screen is left, back.
void Game::stepOptionCount(bool leaving) {
    if (leaving) opCount_ -= opCount_ == 100 ? 40 : opCount_ > 60 ? 1 : 0;
    else if (opCount_ != 60 && opCount_ != 130) ++opCount_;
}

void Game::optionsFrame() {
    if (screen_ != kOptions) return;
    const Input in = opKeys_;
    opKeys_ = {};
    using Page = Menus::Options;
    ++opRowCount_;
    if (opState_ == 0) {  // F_25a2d0
        stepOptionCount(false);
        opFade_ = std::max(0, opFade_ - 4);
        if (opFade_ == 0) opState_ = 1;
        return;
    }
    if (opState_ >= 2) {  // F_25a210
        stepOptionCount(opPage_ != Page::kList);
        opFade_ += 4;
        if (opFade_ < 0x80) return;
        if (opPage_ != Page::kList) { fromOptionPage(); return; }
        menus_.resetPanel();
        if (opState_ == 3) toReplays();
        else if (optionsFrom_ == kModes) toModes(kModes);  // as the original comes back to it: from its start
        else toScreen(kTop);
        return;
    }
    stepOptionCount(false);
    const bool ok = in.accept || in.start;
    auto leave = [&](int beepId, int state) { beep(Beep(beepId)); opState_ = state; opFade_ = 0; };
    if (opPage_ == Page::kList) {
        const int to = (optionChoice_ + (in.down ? 1 : 0) + (in.up ? kOptions_ - 1 : 0)) % kOptions_;
        if (to != optionChoice_) { optionChoice_ = to; opCount_ = 0; beep(kMove); }
        if (in.back) {
            optionChoice_ = kOptionExit;
            opCount_ = 0;
            leave(kBack, 2);
        } else if (ok) {
            if (optionChoice_ == kOptionExit) { leave(kBack, 2); return; }
            if (optionChoice_ == kReplayFiles) {
                if (savePath_.empty()) se(kRefused);
                else leave(kChoose, 3);
                return;
            }
            beep(kChoose);
            opCount_ = 100;
            if (optionChoice_ == kRadio) toFmTime();
            else toOptionPage(optionChoice_ == kPadSetup ? Page::kPad : optionChoice_ == kSoundSetup ? Page::kSound : Page::kBright);
        }
        return;
    }
    Settings& s = saved_.settings;
    const int by = (in.right ? 1 : 0) - (in.left ? 1 : 0);
    auto row = [&](int n) {
        const int to = (opRow_ + (in.down ? 1 : 0) + (in.up ? n - 1 : 0)) % n;
        if (to == opRow_) return;
        opRow_ = to;
        opRowCount_ = 0;
        beep(kMove);
    };
    auto change = [&](int32_t& v, int step, int most) {
        const int to = std::clamp(int(v) + by * step, 0, most);
        if (to == v) return false;
        v = to;
        return true;
    };
    if (opPage_ == Page::kPad) {
        const int action = opRow_ - 1;
        if (opWaiting_) {
            // The next button is the action's; START leaves it as it was.
            if (in.start) { opWaiting_ = false; beep(kBack); }
            else if (in.key >= 0) { s.bind(action, in.key); opWaiting_ = false; beep(kChoose); }
            return;
        }
        row(kPadRows);
        if (in.start || in.back) {
            keepSettings();
            leave(in.back ? kBack : kChoose, 2);
        } else if (opRow_ == 0) {
            if (by || in.accept) { v_.engine.manual = manual_ = !manual_; beep(kMove); }
        } else if (opRow_ == kPadRows - 1) {
            if (change(s.dead, Settings::kDeadStep, Settings::kDeadMost)) beep(kMove);
        } else if (in.accept && action == opRow_ - 1) {
            opWaiting_ = true;
            beep(kChoose);
        }
        return;
    }
    if (ok || in.back) {
        // As the original: taken, or all as it was.
        if (ok) keepSettings();
        else { s = opWas_; song_ = opSong_; useSettings(); }
        leave(ok ? kChoose : kBack, 2);
        return;
    }
    if (opPage_ == Page::kBright) {
        if (change(s.brightness, 1, Settings::kBrightMost)) beep(kMove);
        return;
    }
    row(kSoundRows);
    if (!by) return;
    if (opRow_ < Settings::kVolumes) {
        if (!change(s.volume[opRow_], 1, Settings::kVolumeMost)) return;
        useSettings();
        // Heard at its new level: sound 702 for the effects, 701 for the voice.
        audio_.voices.release(opVoice_);
        const auto& b = showroomBanks_[1];
        const int id = opRow_ == Settings::kSe ? 702 : 701;
        if (opRow_ != Settings::kBgm && b && id >= b->first)
            opVoice_ = audio_.voices.play(b, id - b->first, Mixer::kPlain, 65535, opRow_ == Settings::kVoice ? Mixer::kBothFull : 64, true, opRow_ == Settings::kVoice);
    } else if (opRow_ == 3) {
        s.mono = !s.mono;
        useSettings();
        beep(kMove);
    } else {
        stepSong(by);
        beep(kMove);
    }
}

void Game::drawOptions() {
    Menus::Options o;
    const Settings& s = saved_.settings;
    o.page = screen_ == kFmTime ? Menus::Options::kTime : opPage_;
    o.at = optionChoice_;
    o.count = opCount_;
    o.fade = screen_ == kFmTime ? fmFade_ : opFade_;
    o.leaving = opState_ != 1;
    o.off[kReplayFiles] = savePath_.empty();
    o.frame = menuFrame_;
    o.row = opRow_;
    o.rowCount = opRowCount_;
    switch (o.page) {
    case Menus::Options::kPad:
        o.waiting = opWaiting_;
        o.rows.push_back({"TRANSMISSION", manual_ ? "MT" : "AT"});
        for (int k = 0; k < Settings::kActions; ++k) o.rows.push_back({kActionNames[k], kKeyNames[s.key[k]]});
        o.rows.push_back({"STICK DEAD ZONE", std::to_string(s.dead)});
        o.guide = 10;
        // "Choose the buttons"; the transmission's and the stick's have none.
        o.info = opRow_ > 0 && opRow_ < kPadRows - 1 ? 10 : 0;
        break;
    case Menus::Options::kSound:
        std::copy(s.volume, s.volume + 3, o.volume);
        o.mono = s.mono != 0;
        o.song = songName();
        o.guide = 10;
        o.info = opRow_ < 4 ? 120 + opRow_ : 0;
        break;
    case Menus::Options::kBright:
        o.brightness = s.brightness;
        o.guide = 1;
        o.info = 129;
        break;
    case Menus::Options::kTime:
        o.time = fmTime_;
        o.pressed = fmPressed_;
        o.rowCount = fmCount_;
        o.guide = 1;
        o.info = 134;
        break;
    default: {
        static const int kInfo[kOptions_] = {1, 3, 5, 6, 0, 7};
        o.info = optionChoice_ == kOptionExit && optionsFrom_ == kModes ? 8 : kInfo[optionChoice_];
        o.guide = 2;
        break;
    }
    }
    menus_.options(o);
}

}  // namespace rrv
