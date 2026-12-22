// fl_loops.h - FLIMMER's built-in audio loops (made by FLIMMER itself, no third-party audio). Internal C++.
#pragma once
#include <vector>

namespace flloops {

constexpr int kCount = 12;
const char* name(int i);

struct Loop {
  std::vector<float> L, R;
  double beats = 8.0;   // its own length in beats (at 120 bpm when it was made)
  double root = 60.0;   // its key (MIDI note)
};

// voice: a sung sound for the vocal loops (mono, at fs, its root note)
void make(int which, double fs, const std::vector<float>& choir, double choirRoot, const std::vector<float>& aah, double aahRoot, Loop& out);

}  // namespace flloops
