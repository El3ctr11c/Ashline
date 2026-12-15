// Offline score for Ashline. Build with c++ -O3 -std=c++20 score.cpp -lsndfile
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <sndfile.h>
#include <vector>
using namespace std;
constexpr int rate = 44100, duration = 144, frames = duration * rate;
constexpr double tau = 6.283185307179586;
struct Hall {
  array<vector<float>, 8> lines;
  array<int, 8> ptr{};
  array<double, 8> damp{};
  Hall() {
    int i = 0;
    for (int l : {3257, 4219, 4973, 5881, 7103, 7759, 8513, 9803})
      lines[i++].resize(l);
  }
  array<double, 2> tick(double in) {
    double sum = 0;
    for (int j = 0; j < 8; j++) {
      damp[j] += .28 * (lines[j][ptr[j]] - damp[j]);
      sum += damp[j];
    }
    for (int j = 0; j < 8; j++) {
      lines[j][ptr[j]] =
          float((j == 0 || j == 3 ? in : 0) + .872 * (damp[j] - .25 * sum));
      if (++ptr[j] == int(lines[j].size()))
        ptr[j] = 0;
    }
    return {damp[0] - damp[2] + damp[5], damp[3] + damp[1] - damp[7]};
  }
};
int main(int argc, char **argv) {
  if (argc != 2)
    return 1;
  vector<float> mix(frames * 2);
  mt19937 rng(73);
  auto add = [&](int i, double v, double pan) {
    int j = i % frames;
    mix[2 * j] += v * (1 - pan);
    mix[2 * j + 1] += v * (1 + pan);
  };
  auto hz = [](int note) { return 440 * exp2((note - 69) / 12.); };
  // Suspended chords rise slowly out of the same low pedal tone.
  const int chords[][5] = {{38, 45, 52, 53, 60}, {34, 41, 48, 57, 64},
                           {38, 45, 50, 55, 60}, {33, 40, 47, 55, 62},
                           {34, 41, 48, 53, 57}, {36, 43, 50, 52, 57}};
  for (int k = 0; k < 6; k++)
    for (int j = 0; j < 5; j++) {
      double pitch = hz(chords[k][j]);
      for (int side : {-1, 1}) {
        double f = pitch * exp2(side * .0024), pan = side * .51,
               phase = rng() % 100;
        for (int i = 0; i < rate * 42; i++) {
          double t = double(i) / rate, env = pow(sin(tau * t / 84), 2),
                 a = tau * f * t + phase + .6 * sin(.66 * t + j) +
                     .12 * sin(2.1 * t);
          double sound =
              sin(a) + .19 * sin(2 * a + .3 * sin(.41 * t)) + .076 * sin(3 * a);
          add((24 * k + j) * rate + i,
              sound * env * (.075 - .009 * j) * (.84 + .16 * cos(t * .4 + j)),
              pan);
        }
      }
    }
  // Remote keys. The slightly stretched upper partials die out first.
  const int notes[] = {69, 76, 72, 64, 65, 72, 69, 62, 74, 79, 72, 67,
                       71, 64, 62, 57, 65, 69, 72, 76, 67, 62, 64, 57};
  for (int k = 0; k < 24; k++) {
    int start = (k / 4 * 24 + array{3, 8, 10, 17}[k % 4]) * rate +
                int(rng() % (rate / 2));
    double f = hz(notes[k]), pan = .44 * sin(1.9 * k);
    for (int i = 0; i < rate * 23; i++) {
      double t = double(i) / rate, env = (1 - exp(-5 * t)) * exp(-.26 * t);
      double a = tau * f * t + .17 * sin(2.8 * t) + .48 * sin(.6 * t);
      double tone =
          .084 * env *
          (sin(a) + .38 * sin(a * 1.003) +
           exp(-t * .62) * (.28 * sin(2.01 * a) + .16 * sin(3.98 * a)));
      add(start + i, tone, pan);
      add(start + i + rate * 2.23, tone * .29, -pan);
      add(start + i + rate * 4.94, tone * .16, pan);
    }
  }
  Hall hall;
  double air = 0, sub = 0;
  for (int i = -rate * 24; i < frames; i++) {
    int j = (frames + i) % frames;
    double t = double(j) / rate, n = double(rng()) / rng.max() - .5;
    air += .05 * (n - air);
    sub += .003 * (n - sub);
    double bed = .047 * (air - sub) +
                 .012 * sin(tau * 60 * t + .35 * sin(tau * t / 24)) +
                 .005 * sin(tau * 120 * t);
    auto wet = hall.tick(.5 * (mix[2 * j] + mix[2 * j + 1]) + bed);
    if (i >= 0)
      for (int c : {0, 1})
        mix[2 * j + c] = .56 * mix[2 * j + c] + .78 * wet[c] + bed;
  }
  float peak = .001;
  for (float v : mix)
    peak = max(peak, abs(v));
  for (auto &v : mix)
    v *= .83f / peak;
  SF_INFO info{};
  info.channels = 2;
  info.samplerate = rate;
  info.format = SF_FORMAT_OGG | SF_FORMAT_VORBIS;
  auto file = sf_open(argv[1], SFM_WRITE, &info);
  if (!file)
    return 2;
  double quality = .65;
  sf_command(file, SFC_SET_VBR_ENCODING_QUALITY, &quality, sizeof quality);
  int n = 0;
  while (n < frames) {
    int size = min(4096, frames - n);
    if (sf_writef_float(file, mix.data() + 2 * n, size) != size)
      break;
    n += size;
  }
  int status = sf_close(file);
  return n == frames && !status ? 0 : 3;
}
