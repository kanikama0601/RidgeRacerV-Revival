#include "game/loader.h"

#include <pthread.h>

namespace rrv {

Loader::~Loader() { finish(); }

void* Loader::run(void* self) {
    Loader& l = *static_cast<Loader*>(self);
    l.state_.store(l.current_.read() ? 1 : 2);
    return nullptr;
}

// The next step's reading, on a thread with room for the decoders' work; a step with
// nothing to read is read at once.
bool Loader::start() {
    current_ = std::move(steps_.front());
    steps_.pop_front();
    dropped_ = false;
    running_ = true;
    if (!current_.read) { state_.store(1); return true; }
    state_.store(0);
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 1 << 20);
    auto* t = new pthread_t;
    const bool ok = pthread_create(t, &a, run, this) == 0;
    pthread_attr_destroy(&a);
    if (!ok) {
        delete t;
        state_.store(current_.read() ? 1 : 2);  // read here instead
        return true;
    }
    thread_ = t;
    return true;
}

// At most one step is used a frame, so that what goes to the GPU is spread out.
bool Loader::poll() {
    if (running_) {
        if (state_.load() == 0) return true;
        if (thread_) {
            auto* t = static_cast<pthread_t*>(thread_);
            pthread_join(*t, nullptr);
            delete t;
            thread_ = nullptr;
        }
        running_ = false;
        Step s = std::move(current_);
        current_ = {};
        if (!dropped_ && (state_.load() == 2 || (s.use && !s.use()))) {
            steps_.clear();
            return false;
        }
    }
    if (!steps_.empty()) start();
    return true;
}

bool Loader::drain() {
    while (busy()) {
        if (thread_) {
            auto* t = static_cast<pthread_t*>(thread_);
            pthread_join(*t, nullptr);
            delete t;
            thread_ = nullptr;
        }
        if (!poll()) return false;
    }
    return true;
}

void Loader::cancel() {
    steps_.clear();
    dropped_ = true;
}

void Loader::finish() {
    steps_.clear();
    dropped_ = true;
    if (thread_) {
        auto* t = static_cast<pthread_t*>(thread_);
        pthread_join(*t, nullptr);
        delete t;
        thread_ = nullptr;
    }
    running_ = false;
    current_ = {};
}

}  // namespace rrv
