#pragma once

// A plain __thread variable: the replay arithmetic pass names it directly.
// macOS reaches a C++ thread_local through a wrapper function and keeps the
// variable itself out of the object file's exported symbols.
extern "C" __thread unsigned char gt3_ee_replay_math;

namespace ee {
class ReplayArithmetic {
public:
    explicit ReplayArithmetic(bool enabled) : previous(gt3_ee_replay_math) { gt3_ee_replay_math = enabled; }
    ~ReplayArithmetic() { gt3_ee_replay_math = previous; }
    ReplayArithmetic(const ReplayArithmetic &) = delete;
    ReplayArithmetic &operator=(const ReplayArithmetic &) = delete;
private:
    unsigned char previous;
};
}
