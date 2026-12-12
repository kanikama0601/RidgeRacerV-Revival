// Loading that leaves the screen moving: each step reads (the disc, and what is decoded
// from it) on a thread of its own, then is used on the main thread, which alone may give
// the GPU what was read. The steps go one after another, so each may use what the one
// before set up. While a step reads, the main thread must not read the disc.
#pragma once
#include <atomic>
#include <deque>
#include <functional>

namespace rrv {

class Loader {
public:
    struct Step {
        std::function<bool()> read;  // on the loading thread; may be empty
        std::function<bool()> use;   // on the main thread, once read; may be empty
    };
    Loader() = default;
    Loader(const Loader&) = delete;
    Loader& operator=(const Loader&) = delete;
    ~Loader();

    void add(Step s) { steps_.push_back(std::move(s)); }
    // Each frame, on the main thread: uses the step that has been read and starts the next.
    // False once a step failed; the steps left are dropped.
    bool poll();
    bool busy() const { return running_ || !steps_.empty(); }
    // The steps not yet begun are dropped, and the one reading is not used once read.
    void cancel();
    // Waits for the step reading and drops the rest.
    void finish();
    // Reads and uses every step left, here and now. False once a step failed.
    bool drain();

private:
    static void* run(void* self);
    bool start();
    std::deque<Step> steps_;
    Step current_;
    bool running_ = false, dropped_ = false;
    std::atomic<int> state_{0};  // 0 reading, 1 read, 2 failed
    void* thread_ = nullptr;
};

}  // namespace rrv
