#include "sim/player.hpp"
#include <functional>
using namespace std;
// Only the authority changes the graph. A free signal lead never supplies
// power.
// Ray intersection with the terminal deck. Center clicks retain auto-connect.
int Player::gatePin(Cell gate) const {
  if (abs(sin(in.pitch)) < .001)
    return -1;
  double t = (gate[1] + 1.045 - y - 1.6) / sin(in.pitch);
  double u = x + t * sin(in.yaw) * cos(in.pitch) - gate[0];
  double v = z - t * cos(in.yaw) * cos(in.pitch) - gate[2];
  if (t <= 0 || u > .44 || u < -.14 || v < -.18 || v > 1.18)
    return -1;
  return v < .5 ? 0 : 1;
}
void Player::wiringAction(World &w, Action action) {
  // Cancelling, or right-clicking while holding a lead, drops the lead.
  if (action == Action::WireCancel ||
      (action == Action::WireDisconnect && lead[1] >= 0)) {
    lead = noPin;
    feedback = 0;
    return;
  }
  if (!hasTool(Tool::Wiring))
    return;
  Cell p, q;
  if (!target(w, p, q, 9) || !w.machines.contains(p)) {
    feedback = 1;
    return;
  }
  auto &m = w.machines.at(p);
  if (action == Action::WireUse || action == Action::WireRotate) {
    if (hasOutputPin(m.type)) {
      operateMachine(w, p,
                     action == Action::WireUse ? Action::Use : Action::Rotate);
      emit(Cue::Click, p);
      feedback = 0;
    } else
      feedback = 4;
    return;
  }
  int pin = m.type == Logic ? gatePin(p) : -1;
  if (action == Action::WireDisconnect) {
    if (m.sources.empty()) {
      feedback = 2;
      return;
    }
    if (pin >= 0 && m.sources.size() == 1 && pin != m.pin(0)) {
      feedback = 2;
      return;
    }
    m.unplug(pin >= 0 && m.sources.size() == 2 ? pin
                                               : int(m.sources.size()) - 1);
    w.machineChanges.insert(p);
    feedback = 3;
    emit(Cue::Click, p);
    return;
  }
  if (lead[1] < 0) {
    if (!hasOutputPin(m.type)) {
      feedback = 4;
      return;
    }
    lead = p;
    feedback = 0;
    emit(Cue::Click, p);
    return;
  }
  if (!w.machines.contains(lead) || !hasOutputPin(w.get(lead))) {
    feedback = 4;
    lead = noPin;
    return;
  }
  if (!hasInputPin(m.type)) {
    feedback = 5;
    return;
  }
  if (m.sources.size() >= (m.type == Logic ? 2u : 1u)) {
    feedback = 6;
    return;
  }
  if (hypot(double(p[0] - lead[0]), double(p[1] - lead[1]),
            double(p[2] - lead[2])) > 16) {
    feedback = 7;
    return;
  }
  if (find(m.sources.begin(), m.sources.end(), lead) != m.sources.end()) {
    feedback = 8;
    return;
  }
  vector<Cell> stack{lead};
  set<Cell> visited;
  while (!stack.empty()) {
    auto k = stack.back();
    stack.pop_back();
    if (k == p) {
      feedback = 9;
      return;
    }
    if (!visited.insert(k).second || !w.machines.contains(k))
      continue;
    for (auto v : w.machines.at(k).sources)
      stack.push_back(v);
  }
  if (m.sources.empty()) {
    m.loneB = pin == 1;
    m.sources.push_back(lead);
  } else {
    if (pin >= 0 && m.pin(0) == pin) {
      feedback = 6;
      return;
    }
    if (m.loneB)
      m.sources.insert(m.sources.begin(), lead);
    else
      m.sources.push_back(lead);
    m.loneB = false;
  }
  w.machineChanges.insert(p);
  lead = noPin;
  feedback = 10;
  emit(Cue::Click, p);
}
void World::signals() {
  // Topological evaluation gives multi-gate circuits a single simulation tick.
  map<Cell, vector<Cell>> outgoing;
  map<Cell, int> remaining;
  vector<Cell> ready;
  for (auto &[p, m] : machines) {
    if (m.sources.empty())
      continue;
    remaining[p] = int(m.sources.size());
    for (auto src : m.sources) {
      outgoing[src].push_back(p);
      if (machines.contains(src) && machines.at(src).sources.empty())
        ready.push_back(src);
    }
  }
  set<Cell> done;
  for (size_t i = 0; i < ready.size(); i++) {
    auto src = ready[i];
    if (!done.insert(src).second)
      continue;
    for (Cell dest : outgoing[src]) {
      if (--remaining[dest])
        continue;
      auto &m = machines.at(dest);
      int n = 0;
      for (auto v : m.sources)
        n += machines.at(v).active != 0;
      bool high = m.type != Logic ? n > 0
                  : m.dir == 0    ? n == int(m.sources.size())
                  : m.dir == 1    ? n > 0
                                  : n == 0;
      if (m.enabled != high) {
        m.enabled = high;
        machineChanges.insert(dest);
      }
      if (m.type == Logic || m.type == Lamp) {
        if (m.active != int(high))
          machineChanges.insert(dest);
        m.active = high;
      }
      ready.push_back(dest);
    }
  }
}
void World::relayYard() {
  Cell a{-3, 19, -2}, b{-3, 19, 0}, gate{0, 19, -1}, lamp{3, 19, -1};
  put(a, Switch);
  put(b, Switch);
  put(gate, Logic);
  put(lamp, Lamp);
  machines.at(a).charge = 1;
  machines.at(b).charge = 1;
  machines.at(gate).sources = {a, b};
  machines.at(lamp).sources = {gate};
  runFactory(0);
}
