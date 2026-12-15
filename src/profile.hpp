#pragma once
// ===========================================================================
//  profile.hpp  —  a tiny section profiler
// ===========================================================================
//  Put PROFILE("name"); at the top of a block and the time until the end of
//  that block is recorded under "name". Run the game with ASHLINE_PROFILE=1
//  and every two seconds it prints, per section, how often it ran and its
//  average and worst time:
//
//      ASHLINE_PROFILE=1 ./build/ashline
//
//  Measure before optimising: the slow part is rarely where you'd guess.
//  When ASHLINE_PROFILE is not set the cost is one clock read per section.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

class Profiler {
public:
  struct Stats {
    int calls = 0;
    double total = 0, worst = 0; // milliseconds
  };
  static Profiler &get() {
    static Profiler instance; // created on first use
    return instance;
  }
  bool enabled() const { return on; }
  void record(const char *name, double ms) {
    auto &s = sections[name];
    s.calls++;
    s.total += ms;
    s.worst = ms > s.worst ? ms : s.worst;
  }
  // Called once per frame; prints and resets every `period` seconds.
  void frameDone() {
    if (!on)
      return;
    double now = seconds();
    if (now - lastReport < period)
      return;
    std::fprintf(stderr, "--- profile, last %.0f s ---\n", now - lastReport);
    std::fprintf(stderr, "%-24s %7s %9s %9s\n", "section", "calls", "avg ms",
                 "worst ms");
    for (auto &[name, s] : sections)
      std::fprintf(stderr, "%-24s %7d %9.3f %9.3f\n", name.c_str(), s.calls,
                   s.total / s.calls, s.worst);
    sections.clear();
    lastReport = now;
  }

private:
  Profiler() : on(std::getenv("ASHLINE_PROFILE")), lastReport(seconds()) {}
  static double seconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
  }
  bool on;
  double lastReport, period = 2;
  std::map<std::string, Stats> sections;
};

// Measures from construction to the end of the enclosing block.
class ScopeTimer {
public:
  explicit ScopeTimer(const char *name)
      : name(name), start(std::chrono::steady_clock::now()) {}
  ~ScopeTimer() {
    auto &p = Profiler::get();
    if (p.enabled())
      p.record(name, std::chrono::duration<double, std::milli>(
                         std::chrono::steady_clock::now() - start)
                         .count());
  }

private:
  const char *name;
  std::chrono::steady_clock::time_point start;
};

#define PROFILE_JOIN2(a, b) a##b
#define PROFILE_JOIN(a, b) PROFILE_JOIN2(a, b)
#define PROFILE(name) ScopeTimer PROFILE_JOIN(profileTimer, __LINE__)(name)
