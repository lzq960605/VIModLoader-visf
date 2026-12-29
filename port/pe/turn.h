#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

class Turn {
public:
    uint32_t us() const { return us_; }
    void frame(uint64_t took) {
        if (took < kShortest) return;
        const uint32_t t = took > kLongest ? kLongest : static_cast<uint32_t>(took);
        best_ = best_ == 0 || t < best_ ? t : best_ + best_ / kForget;
        const uint32_t most = best_ / 3;
        us_ = t > best_ + best_ / 10 ? us_ * 2 / 3 : us_ + kStep;
        us_ = us_ > most ? most : us_;
        us_ = us_ < kLeast ? kLeast : us_;
    }

    uint32_t us(bool in_charge, bool waiting = false) const {
        const uint32_t least = !in_charge ? 0 : waiting ? kWaiting : kInCharge;
        return us_ < least ? least : us_;
    }

private:
    static constexpr uint32_t kInCharge = 11000, kWaiting = 40000;
    static constexpr uint32_t kLeast = 2000, kStep = 1000, kShortest = 4000, kLongest = 100000, kForget = 100;
    uint32_t us_ = kLeast, best_ = 0;
};

class FrameShare {
public:
    void frame(uint32_t id, uint64_t now) {
        if (id == id_ && now - began_ < kStopped) return;
        id_ = id, began_ = now, used_ = 0;
    }
    uint32_t us(uint32_t turn, bool paints) const {
        const uint32_t left = turn > used_ ? turn - used_ : 0;
        return paints ? turn : left < kLeast ? kLeast : left;
    }
    void worked(uint64_t us) { used_ += static_cast<uint32_t>(us); }

private:
    static constexpr uint32_t kLeast = 2000, kStopped = 100000;
    uint32_t id_ = 0, used_ = 0;
    uint64_t began_ = 0;
};

struct Nap {
    static constexpr uint32_t kMost = 33;
    static constexpr int kInAFrame = 2;
    uint32_t late;
    int left;
    void slept(uint32_t asked, uint32_t took) {
        const uint32_t over = took > asked ? took - asked : 0;
        late = over < kMost ? over : kMost, left = kInAFrame;
    }
    bool paid(uint32_t ask) {
        if (left <= 0 || ask > late) return false;
        late -= ask, left--;
        return true;
    }
};

class FrameClock {
public:
    uint64_t now(uint64_t frame, uint64_t entered, uint64_t real) {
        if (!entered || entered > real) entered = started_ && frame == frame_ ? entered_ : real;
        if (frame != frame_ || !started_) {
            const int64_t apart = static_cast<int64_t>(entered - frame) - lead_;
            lead_ += !started_ || apart > kApart || apart < -kApart ? apart : apart / kSlowly;
            frame_ = frame, entered_ = entered, started_ = true;
        } else if (entered > entered_ + kStopped) {
            lead_ = static_cast<int64_t>(entered - frame);
        }
        const uint64_t at = frame + static_cast<uint64_t>(lead_) + (real - entered);
        return last_ = at > last_ ? at : last_;
    }

private:
    static constexpr int64_t kApart = 80000, kSlowly = 32;
    static constexpr uint64_t kStopped = 250000;
    uint64_t frame_ = 0, entered_ = 0, last_ = 0;
    int64_t lead_ = 0;
    bool started_ = false;
};

}
}
