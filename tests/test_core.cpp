// Host unit tests for the pure-C++ core (protocol, predictor, history, programs).
// Build & run:  make -C tests
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "../components/govee_h5198/h5198_decode.h"
#include "../components/cook_assistant/fuel.h"
#include "../components/cook_assistant/history.h"
#include "../components/cook_assistant/predictor.h"
#include "../components/cook_assistant/program.h"
#include "../components/standalone/local_url.h"
#include "../components/standalone/ai_photo.h"
#include "../components/standalone/photo_core.h"
#include "../components/cook_assistant/links.h"
#include "../components/standalone/telegram_token.h"
#include "../components/gravity980/protocol.h"
#include "../components/standalone/pin_auth.h"

static int failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
      failures++;                                                       \
    }                                                                   \
  } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((a) - (b)) <= (tol))

using namespace g980proto;

// ---------------------------------------------------------------- protocol

static std::vector<uint8_t> frame(uint16_t p1, uint16_t s1, uint16_t p2, uint16_t s2, uint16_t p3, uint16_t s3,
                                  bool alarm, bool fan, bool door, size_t len = 16) {
  std::vector<uint8_t> f(len, 0);
  auto put = [&](size_t o, uint16_t v) {
    f[o] = v >> 8;
    f[o + 1] = v & 0xFF;
  };
  put(0, p1);
  put(2, s1);
  f[4] = alarm ? ALARM_FIRING : ALARM_SILENT;
  put(6, p2);
  put(8, s2);
  put(10, p3);
  put(12, s3);
  f[14] = fan ? FAN_ON_BIT : 0;
  f[15] = door ? DOOR_OPEN_BIT : 0;
  if (len > 16) {
    f[16] = 0x10;
    f[18] = 0x11;
  }
  return f;
}

static void test_protocol() {
  std::printf("protocol\n");
  // Example from the protocol doc.
  const uint8_t doc[] = {0x00, 0x69, 0x00, 0xE1, 0x10, 0x00, 0x00, 0x45, 0x00, 0x60, 0x00, 0x49, 0x00, 0x5F, 0x10, 0x00};
  Status s;
  CHECK(parse_status(doc, sizeof(doc), s));
  CHECK(s.probe[PROBE_PIT].temp_f == 105 && s.probe[PROBE_PIT].target_f == 225);
  CHECK(s.probe[PROBE_FOOD1].temp_f == 69 && s.probe[PROBE_FOOD1].target_f == 96);
  CHECK(s.probe[PROBE_FOOD2].temp_f == 73 && s.probe[PROBE_FOOD2].target_f == 95);
  CHECK(!s.alarm_firing && s.fan_on && !s.door_open);

  auto f = frame(1000, 4096, 150, 4096, 1000, 4096, false, false, true);
  CHECK(parse_status(f.data(), f.size(), s));
  CHECK(!s.probe[PROBE_PIT].present && !s.probe[PROBE_PIT].has_target);
  CHECK(s.probe[PROBE_FOOD1].present && s.door_open);

  // Stream reassembly: 16-byte frames, split arbitrarily, with leading garbage.
  for (size_t flen : {size_t(16), size_t(20)}) {
    FrameAssembler a;
    std::vector<uint8_t> stream = {0xAB, 0xCD, 0x01};
    for (int i = 0; i < 6; i++) {
      auto fr = frame(200 + i, 225, 100 + i, 203, 1000, 4096, i == 3, true, false, flen);
      stream.insert(stream.end(), fr.begin(), fr.end());
    }
    std::vector<Status> got;
    for (size_t i = 0; i < stream.size(); i += 7) {
      size_t n = std::min<size_t>(7, stream.size() - i);
      a.feed(stream.data() + i, n, [&](const uint8_t *d, size_t len) {
        Status st;
        if (parse_status(d, len, st))
          got.push_back(st);
      });
    }
    CHECK(a.frame_size() == flen);
    CHECK(got.size() >= 5);
    if (got.size() >= 5) {
      CHECK(got[0].probe[PROBE_PIT].temp_f == 200 || got[0].probe[PROBE_PIT].temp_f == 201);
      CHECK(got.back().probe[PROBE_FOOD1].temp_f == 104 || got.back().probe[PROBE_FOOD1].temp_f == 105);
    }
  }

  // BLE heartbeat payload.
  std::vector<uint8_t> ble = {0x00, 0x19, 0x10, 0x00};
  auto fr = frame(250, 250, 160, 203, 1000, 4096, false, true, false);
  ble.insert(ble.end(), fr.begin(), fr.end());
  const uint8_t *pl;
  size_t pll;
  CHECK(ble_status_payload(ble.data(), ble.size(), &pl, &pll) && pll == 16);
  const uint8_t wifi[] = {0x07, 0x10, 0x50, 0, 0, 3, 'a', 'b', 'c'};
  CHECK(!ble_status_payload(wifi, sizeof(wifi), &pl, &pll));

  // Commands: only setpoints, range checked.
  std::vector<uint8_t> cmd;
  CHECK(build_target_command(PROBE_PIT, 250, false, cmd));
  CHECK(cmd == std::vector<uint8_t>({0xFF, 0x00, 0x00, 0xFA}));
  CHECK(build_target_command(PROBE_FOOD2, 203, true, cmd));
  CHECK(cmd == std::vector<uint8_t>({0x00, 0x19, 0x04, 0x00, 0xFF, 0x03, 0x00, 0xCB}));
  CHECK(!build_target_command(PROBE_PIT, 150, false, cmd));
  CHECK(!build_target_command(PROBE_FOOD1, 400, false, cmd));
}

// ---------------------------------------------------------------- cook simulation
//
// "Truth" model used to test the predictor. It is deliberately different from
// the predictor's internal model: a two-node (surface/core) heat model with
// moisture-limited evaporative cooling, which produces a realistic stall.

struct Meat {
  float core, surface, moisture;
  float k_surf, k_core, evap, evap_depletion;
};

static Meat make_meat(float weight_kg, bool stalls) {
  float s = std::pow(3.6f / weight_kg, 2.0f / 3.0f);
  return {4.0f, 4.0f, stalls ? 1.0f : 0.0f, 1.2f * s, 0.32f * s, 100.0f, 0.18f / std::sqrt(weight_kg / 3.6f)};
}

static void step_meat(Meat &m, float pit, float dt_h, bool wrapped) {
  float e = 0;
  if (m.moisture > 0 && m.surface > 63.0f) {
    float act = std::min(1.0f, (m.surface - 63.0f) / 8.0f);
    e = m.evap * act * std::sqrt(m.moisture) * (wrapped ? 0.15f : 1.0f);
    m.moisture -= m.evap_depletion * act * dt_h * (wrapped ? 0.6f : 1.0f) * (1.0f + (pit - 107.0f) / 60.0f);
    if (m.moisture < 0)
      m.moisture = 0;
  }
  float dsurf = m.k_surf * (pit - m.surface) - e - m.k_core * 1.5f * (m.surface - m.core);
  float dcore = m.k_core * (m.surface - m.core) * 2.0f;
  m.surface += dsurf * dt_h;
  m.core += dcore * dt_h;
}

struct CookResult {
  float actual_total_min;
  std::vector<std::pair<float, float>> checkpoints;  // (elapsed_min, predicted_remaining_min)
  bool stall_detected;
  cook::CookRecord record;
  bool have_record;
};

static CookResult run_cook(float weight_kg, float pit_c, float target_c, int profile, const cook::Priors &pri,
                           bool wrap_at_stall, const std::vector<cook::PlanSegment> &plan_template, bool verbose,
                           float pit_bias = 0.0f) {
  cook::Predictor p;
  p.set_profile(profile);
  p.set_target(target_c);
  p.set_weight(weight_kg);
  p.set_priors(pri);
  Meat m = make_meat(weight_kg, cook::profiles()[profile].stalls);
  CookResult r{NAN, {}, false, {}, false};
  const float dt = 1.0f / 3600.0f * 10;  // 10 s
  double t = 0;
  bool wrapped = false;
  float pit = pit_c;
  std::vector<cook::PlanSegment> plan = plan_template;
  for (int i = 0; i < int(30 * 360); i++) {
    // Pit noise: slow wobble.
    float pit_meas = pit + pit_bias + 4.0f * std::sin(float(t) * 3.0f);
    step_meat(m, pit_meas, dt, wrapped);
    t += dt;
    float probe = m.core + 0.1f * std::sin(float(t) * 50.0f);
    p.add_sample(t, probe, pit_meas, pit);
    if (p.take_stall_started()) {
      r.stall_detected = true;
      if (wrap_at_stall) {
        wrapped = true;
        p.set_wrapped(true);
      }
    }
    // Plan for this simple test: pit change when core hits a threshold.
    if (!plan.empty() && plan.size() > 1 && plan[0].until == cook::PlanSegment::FOOD_GTE && m.core >= plan[0].value) {
      plan.erase(plan.begin());
      pit = plan[0].pit_c;
    }
    int minute = int(t * 60 + 0.5);
    if (i % 6 == 0 && minute % 60 == 0 && minute > 0) {
      auto pr = p.predict(plan, pit);
      r.checkpoints.push_back({float(minute), pr.valid ? pr.minutes : NAN});
      if (verbose)
        std::printf("    t=%4d min core=%5.1f %-9s rate=%5.1f k=%.3f pred=%6.0f [%4.0f..%4.0f]\n", minute, m.core,
                    cook::phase_name(p.phase()), p.rate_c_per_h(), p.k_pre(), pr.minutes, pr.minutes_low,
                    pr.minutes_high);
    }
    if (m.core >= target_c && std::isnan(r.actual_total_min)) {
      r.actual_total_min = float(t * 60);
    }
    if (!std::isnan(r.actual_total_min) && t * 60 > r.actual_total_min + 7) {
      r.have_record = p.take_completed(r.record);
      break;
    }
  }
  return r;
}

static float mean_abs_error_pct(const CookResult &r, float from_frac) {
  double s = 0;
  int n = 0;
  for (auto &c : r.checkpoints) {
    if (std::isnan(c.second) || c.first < from_frac * r.actual_total_min)
      continue;
    float actual_remaining = r.actual_total_min - c.first;
    if (actual_remaining < 30)
      continue;
    s += std::fabs(c.second - actual_remaining) / r.actual_total_min;
    n++;
  }
  return n ? float(100 * s / n) : NAN;
}

static void test_predictor() {
  std::printf("predictor\n");
  cook::CookHistory hist;
  int pork = cook::profile_index("Pork shoulder");
  CHECK(pork > 0);

  // 1) First pork shoulder, no history.
  auto pri = hist.priors(pork, 3.6f, 107.0f, false);
  std::printf("  cook 1 (no history): k=%.3f stall=%.1fh\n", pri.k, pri.stall_h);
  auto r1 = run_cook(3.6f, 107.0f, 93.0f, pork, pri, false, {}, true);
  float e1 = mean_abs_error_pct(r1, 0.0f);
  std::printf("  actual %.0f min, stall detected %d, mean |error| %.1f%% of cook\n", r1.actual_total_min,
              r1.stall_detected, e1);
  CHECK(r1.stall_detected);
  CHECK(!std::isnan(r1.actual_total_min) && r1.actual_total_min > 8 * 60 && r1.actual_total_min < 20 * 60);
  CHECK(r1.have_record);
  CHECK(mean_abs_error_pct(r1, 0.5f) < 15.0f);

  // 2) Learn from it, then cook a similar (slightly bigger) shoulder.
  hist.add(r1.record);
  std::printf("  record: k_pre=%.3f k_post=%.3f stall=%.2fh total=%.2fh onset=%.1f\n", r1.record.k_pre,
              r1.record.k_post, r1.record.stall_h, r1.record.total_h, r1.record.stall_onset_c);
  auto pri2 = hist.priors(pork, 4.0f, 107.0f, false);
  std::printf("  cook 2 (1 similar cook): k=%.3f stall=%.1fh conf=%.2f\n", pri2.k, pri2.stall_h, pri2.confidence);
  auto r2 = run_cook(4.0f, 107.0f, 93.0f, pork, pri2, false, {}, false);
  float e2_early = mean_abs_error_pct(r2, 0.0f);
  // Same cook without history, for comparison.
  auto r2n = run_cook(4.0f, 107.0f, 93.0f, pork, hist.priors(-1, 4.0f, 107.0f, false), false, {}, false);
  (void) r2n;
  cook::CookHistory empty;
  auto r2b = run_cook(4.0f, 107.0f, 93.0f, pork, empty.priors(pork, 4.0f, 107.0f, false), false, {}, false);
  float e2b_early = mean_abs_error_pct(r2b, 0.0f);
  std::printf("  cook 2 error: with history %.1f%%, without %.1f%%\n", e2_early, e2b_early);
  CHECK(e2_early < e2b_early);

  // 3) Pre-cook estimate from history should be close to the actual time.
  {
    cook::Predictor p;
    p.set_profile(pork);
    p.set_target(93.0f);
    p.set_priors(pri2);
    float est = p.estimate_total_minutes(4.0f, 107.0f, {});
    std::printf("  pre-cook estimate %.0f min vs actual %.0f min\n", est, r2.actual_total_min);
    CHECK(std::fabs(est - r2.actual_total_min) / r2.actual_total_min < 0.25f);
  }

  // 4) Program plan: 107 °C until 74 °C (165 °F), then 149 °C (300 °F): faster than staying at 107.
  {
    std::vector<cook::PlanSegment> plan(2);
    plan[0].pit_c = 107.0f;
    plan[0].until = cook::PlanSegment::FOOD_GTE;
    plan[0].value = 74.0f;
    plan[1].pit_c = 149.0f;
    auto r4 = run_cook(3.6f, 107.0f, 93.0f, pork, hist.priors(pork, 3.6f, 107.0f, false), false, plan, false);
    std::printf("  programmed cook actual %.0f min, error %.1f%%\n", r4.actual_total_min, mean_abs_error_pct(r4, 0.0f));
    CHECK(r4.actual_total_min < r1.actual_total_min);
    CHECK(mean_abs_error_pct(r4, 0.3f) < 20.0f);
  }

  // 5) Wrapping at the stall shortens the cook and the predictor follows.
  {
    auto r5 = run_cook(3.6f, 107.0f, 93.0f, pork, hist.priors(pork, 3.6f, 107.0f, true), true, {}, false);
    std::printf("  wrapped cook actual %.0f min, error after stall %.1f%%\n", r5.actual_total_min,
                mean_abs_error_pct(r5, 0.5f));
    CHECK(r5.actual_total_min < r1.actual_total_min);
  }

  // 6) Poultry: no stall expected.
  {
    int poultry = cook::profile_index("Poultry");
    auto r6 = run_cook(2.0f, 150.0f, 74.0f, poultry, hist.priors(poultry, 2.0f, 150.0f, false), false, {}, false);
    std::printf("  poultry actual %.0f min, stall %d, error %.1f%%\n", r6.actual_total_min, r6.stall_detected,
                mean_abs_error_pct(r6, 0.0f));
    CHECK(!r6.stall_detected);
  }

  // 6b) Cold, windy day: the pit holds 12 °C under its setpoint. The predictor
  // is told the setpoint but should plan with what the pit actually holds.
  {
    auto r = run_cook(3.6f, 107.0f, 93.0f, pork, hist.priors(pork, 3.6f, 107.0f, false), false, {}, false, -12.0f);
    float e = mean_abs_error_pct(r, 0.3f);
    std::printf("  cold-day cook (pit 12 C under setpoint) actual %.0f min, error %.1f%%\n", r.actual_total_min, e);
    CHECK(e < 20.0f);
  }
  // 6c) Environment changes priors: dry air lengthens the expected stall.
  {
    cook::Environment dry, humid;
    dry.humidity = 15;
    humid.humidity = 85;
    auto pd = empty.priors(pork, 3.6f, 107.0f, false, dry);
    auto ph = empty.priors(pork, 3.6f, 107.0f, false, humid);
    CHECK(pd.stall_h > ph.stall_h);
  }

  // 7) History persistence round trip and capacity.
  {
    cook::CookHistory h;
    for (int i = 0; i < 45; i++) {
      cook::CookRecord rec = r1.record;
      rec.weight_kg = 3.0f + i * 0.01f;
      h.add(rec);
    }
    CHECK(h.count() == cook::CookHistory::CAPACITY);
    cook::CookRecord blob[cook::CookHistory::CAPACITY];
    h.save(blob, cook::CookHistory::CAPACITY);
    cook::CookHistory h2;
    h2.load(blob, cook::CookHistory::CAPACITY);
    CHECK(h2.count() == h.count());
    CHECK(std::fabs(h2.records().back().weight_kg - (3.0f + 44 * 0.01f)) < 1e-4f);
  }

  // 8) Probe slip detection.
  {
    cook::Predictor p;
    p.set_target(93.0f);
    double t = 0;
    for (int i = 0; i < 120; i++, t += 1.0 / 60)
      p.add_sample(t, 40.0f + i * 0.1f, 110.0f);
    CHECK(!p.probe_suspect());
    p.add_sample(t, 100.0f, 110.0f);
    t += 1.0 / 60;
    p.add_sample(t, 101.0f, 110.0f);
    CHECK(p.probe_suspect());
  }
}

// ---------------------------------------------------------------- programs

static void test_program() {
  std::printf("program\n");
  std::vector<std::string> probes = {"pit", "food1", "food2"};
  cook::Program prog;
  std::string err;
  const char *text =
      "name: Pork butt\n"
      "pit 250 until food1 >= 165 for 30m\n"
      "pit 300 until food1 >= 200; hold 160 notify \"Pork done - resting\"";
  CHECK(cook::parse_program(text, probes, true, prog, err));
  CHECK(prog.name == "Pork butt");
  CHECK(prog.steps.size() == 3);
  NEAR(prog.steps[0].pit_c, (250 - 32) * 5.0f / 9.0f, 0.01f);
  CHECK(prog.steps[0].until.size() == 1 && prog.steps[0].until[0].hold_min == 30);
  CHECK(prog.steps[2].hold && prog.steps[2].notify == "Pork done - resting");

  // Round trip.
  std::string canon = cook::format_program(prog, probes, true);
  cook::Program p2;
  CHECK(cook::parse_program(canon, probes, true, p2, err));
  CHECK(p2.steps.size() == 3);

  // Errors are reported with the step number.
  CHECK(!cook::parse_program("pit 250 until food9 >= 160", probes, true, p2, err));
  CHECK(err.find("step 1") != std::string::npos && err.find("food9") != std::string::npos);
  CHECK(!cook::parse_program("pit 250; pit until", probes, true, p2, err));
  CHECK(err.find("step 2") != std::string::npos);

  // Mixed units and other conditions.
  CHECK(cook::parse_program("pit 110C until food2 done or after 2h; pit 275F until stall_end food1; shutdown",
                            probes, true, p2, err));
  CHECK(p2.steps[0].until.size() == 2 && p2.steps[0].until[1].type == cook::Condition::AFTER &&
        p2.steps[0].until[1].value == 120);
  NEAR(p2.steps[1].pit_c, (275 - 32) * 5.0f / 9.0f, 0.01f);
  CHECK(p2.steps[2].shutdown);

  // Run it.
  cook::ProgramRunner run;
  run.load(prog);
  auto o = run.start(0);
  CHECK(o.set_pit && std::fabs(o.pit_c - 121.11f) < 0.1f);
  cook::RunnerInputs in;
  in.temp_c = {121, 60, NAN};
  in.done = {false, false, false};
  in.stall_started = in.stall_ended = {false, false, false};
  double t = 0;
  for (; t < 100; t += 1) {
    o = run.tick(t, in);
    CHECK(!o.step_changed);
  }
  in.temp_c[1] = 74.0f;  // 165.2 °F
  bool advanced = false, dipped = false;
  for (int i = 0; i < 40 && !advanced; i++, t += 1) {
    o = run.tick(t, in);
    if (o.step_changed) {
      advanced = true;
      CHECK(i >= 29);  // held 30 minutes
      CHECK(std::fabs(o.pit_c - 148.89f) < 0.1f);
    }
    // A brief dip resets the hold timer.
    if (i == 10 && !dipped) {
      dipped = true;
      in.temp_c[1] = 73.0f;
      run.tick(t, in);
      in.temp_c[1] = 74.0f;
      i = -1;  // restart count
    }
  }
  CHECK(advanced && run.step() == 1);
  std::string d = run.describe(t, in, probes, true);
  std::printf("  %s\n", d.c_str());
  CHECK(d.find("Step 2/3") != std::string::npos);

  // Plan for the predictor.
  auto plan = run.plan_for_probe(1, t, NAN);
  CHECK(plan.size() == 2 && plan[0].until == cook::PlanSegment::FOOD_GTE);

  in.temp_c[1] = 93.5f;
  o = run.tick(t, in);
  CHECK(o.step_changed && o.notifications.size() == 1 && o.finished);
  CHECK(run.state() == cook::ProgramRunner::State::FINISHED);
  NEAR(run.commanded_pit(), 71.11f, 0.1f);

  // Pause / resume re-asserts the setpoint.
  cook::ProgramRunner r2;
  r2.load(prog);
  r2.start(0);
  r2.pause(1, "manual setpoint change");
  CHECK(r2.state() == cook::ProgramRunner::State::PAUSED);
  auto ro = r2.resume(5);
  CHECK(ro.set_pit && r2.state() == cook::ProgramRunner::State::RUNNING);
  auto so = r2.skip(6);
  CHECK(so.step_changed && r2.step() == 1);

  // Skip from a pause into a step without its own pit: the program's pit is sent again (the pause was a hand-set one),
  // or the program would pause again for the same change. Skip while running sends nothing extra.
  std::string e3;
  cook::Program p3;
  CHECK(cook::parse_program("pit 250 until after 2h; notify \"wrap\" until after 1h; pit 200 until after 1h", {"pit", "food1"}, true, p3, e3));
  cook::ProgramRunner r3;
  r3.load(p3);
  r3.start(0);
  r3.pause(1, "pit target changed outside the program");
  auto s3 = r3.skip(2);
  CHECK(s3.set_pit && std::fabs(s3.pit_c - r3.commanded_pit()) < 0.01f && r3.step() == 1);
  r3.start(10);
  CHECK(!r3.skip(11).set_pit && r3.step() == 1);
}

// Regression tests for review findings.
static void test_regressions() {
  std::printf("regressions\n");
  std::vector<std::string> probes = {"pit", "food1", "food2"};
  std::string err;
  cook::Program p;
  // Pause doesn't count towards 'after'; step elapsed stays correct while paused.
  CHECK(cook::parse_program("pit 250 until after 2h; pit 275", probes, true, p, err));
  cook::ProgramRunner r;
  r.load(p);
  r.start(300);
  r.pause(400, "test");
  NEAR(r.step_elapsed_min(450), 100.0, 0.01);
  r.resume(500);
  cook::RunnerInputs in;
  in.temp_c = {120, 60, NAN};
  in.done = in.stall_started = in.stall_ended = {false, false, false};
  CHECK(!r.tick(519, in).step_changed);  // 100 + 19 = 119 min elapsed
  CHECK(r.tick(521, in).step_changed);   // 121 min
  // A probe dropout freezes a 'for' timer instead of resetting it.
  CHECK(cook::parse_program("pit 250 until food1 >= 165 for 30m; pit 275", probes, true, p, err));
  cook::ProgramRunner r2;
  r2.load(p);
  r2.start(0);
  in.temp_c[1] = cook::profiles()[0].stall_onset_c + 20;  // well above 165F
  for (int m = 0; m < 29; m++)
    r2.tick(m, in);
  in.temp_c[1] = NAN;
  r2.tick(29, in);
  in.temp_c[1] = 80;
  CHECK(!r2.tick(30, in).step_changed);  // the dropout minute doesn't count towards the 30
  CHECK(r2.tick(31, in).step_changed);
  // 'for' after every condition type round-trips; units with a space; mismatched units rejected.
  CHECK(cook::parse_program("pit 250 until food1 stall ends for 30m or after 2 h", probes, true, p, err));
  CHECK(p.steps[0].until[0].hold_min == 30 && p.steps[0].until[1].value == 120);
  cook::Program p3;
  CHECK(cook::parse_program(cook::format_program(p, probes, true), probes, true, p3, err));
  {  // a notify text with a double quote in it (an AI program said 'Rest it "tented"') reads back
    cook::Program q, q2;
    CHECK(cook::parse_program("hold 200 notify 'Rest it \"tented\"'", probes, true, q, err));
    CHECK(cook::parse_program(cook::format_program(q, probes, true), probes, true, q2, err));
    CHECK(q2.steps.size() == 1 && q2.steps[0].notify == q.steps[0].notify);
  }
  CHECK(cook::parse_program("pit 250 until food1 >= 165 F", probes, true, p, err));
  NEAR(p.steps[0].until[0].value, 73.89f, 0.01f);
  CHECK(!cook::parse_program("pit 30m", probes, true, p, err));
  CHECK(!cook::parse_program("pit 250 until after 2F", probes, true, p, err));
  CHECK(!cook::parse_program("pit 250 until after 17:30", probes, true, p, err));
  {  // a notification after the conditions (the AI planner writes reminders that way) is sent when they're met
    cook::Program n, n2;
    CHECK(cook::parse_program("pit 275 until food1 >= 165 notify \"Wrap with sauce\"; pit 275 until food1 >= 203 or food2 >= 203 alert 'Done'",
                              probes, true, n, err));
    CHECK(n.steps.size() == 2 && n.steps[0].notify.empty() && n.steps[0].notify_done == "Wrap with sauce" &&
          n.steps[1].notify_done == "Done");
    CHECK(n.steps[0].until.size() == 1 && n.steps[1].until.size() == 2);
    CHECK(cook::parse_program(cook::format_program(n, probes, true), probes, true, n2, err));
    CHECK(n2.steps.size() == 2 && n2.steps[0].notify_done == "Wrap with sauce");
    CHECK(cook::parse_program("pit 275 notify \"a\" until food1 >= 165 notify \"b\"", probes, true, n2, err));
    CHECK(n2.steps[0].notify == "a" && n2.steps[0].notify_done == "b");
    cook::ProgramRunner r;
    r.load(n);
    auto o = r.start(0);
    CHECK(o.notifications.empty());
    cook::RunnerInputs in;
    in.temp_c = {135.0f, 60.0f, 50.0f};
    in.done = {false, false, false};
    in.stall_started = {false, false, false};
    in.stall_ended = {false, false, false};
    o = r.tick(1, in);
    CHECK(o.notifications.empty() && r.step() == 0);
    in.temp_c[1] = 74.0f;  // 165 °F: the stall, wrap now
    o = r.tick(2, in);
    CHECK(r.step() == 1 && o.notifications.size() == 1 && o.notifications[0] == "Wrap with sauce");
    in.temp_c[2] = 95.5f;  // food2 at 204 °F: done
    o = r.tick(3, in);
    CHECK(o.finished && o.notifications.size() == 1 && o.notifications[0] == "Done");
  }
  {  // keep (hold mode) and turbo: parse, read back, run
    cook::Program k, k2;
    CHECK(cook::parse_program("pit 225 until food1 >= 115; pit 700 turbo on until food1 >= 128; turbo off keep food1 at 140",
                              probes, true, k, err));
    CHECK(k.steps.size() == 3 && k.steps[1].turbo == 1 && k.steps[2].turbo == 0);
    CHECK(k.steps[2].keep_probe == 1 && k.steps[2].hold && std::isnan(k.steps[2].pit_c));
    NEAR(k.steps[2].keep_c, 60.0f, 0.01f);
    std::string kt = cook::format_program(k, probes, true);
    CHECK(kt.find("keep food1 140") != std::string::npos && kt.find("turbo on") != std::string::npos);
    CHECK(cook::parse_program(kt, probes, true, k2, err));
    CHECK(k2.steps.size() == 3 && k2.steps[2].keep_probe == 1 && k2.steps[1].turbo == 1);
    CHECK(!cook::parse_program("keep pit 150", probes, true, k2, err));
    CHECK(!cook::parse_program("keep food1", probes, true, k2, err));
    CHECK(!cook::parse_program("turbo max", probes, true, k2, err));
    cook::ProgramRunner r;
    r.load(k);
    auto o = r.start(0);
    CHECK(o.turbo == -1 && r.keep_probe() == -1);
    cook::RunnerInputs in;
    in.temp_c = {107.0f, 47.0f};
    in.done = {false, false};
    in.stall_started = {false, false};
    in.stall_ended = {false, false};
    o = r.tick(1, in);
    CHECK(o.step_changed && o.turbo == 1 && r.step() == 1);
    in.temp_c[1] = 54.0f;
    o = r.tick(2, in);
    CHECK(o.turbo == 0 && r.keep_probe() == 1 && std::isnan(r.commanded_pit()));
    NEAR(r.keep_c(), 60.0f, 0.01f);
    // Turbo in effect follows the last turbo on/off up to the step.
    CHECK(!r.turbo_in_effect());
    // After a restart: a finished keep program goes on keeping (it isn't lost), with no pit target of its own.
    cook::ProgramRunner rf;
    rf.load(k);
    rf.restore(2, 30, 100, false, true);
    CHECK(rf.state() == cook::ProgramRunner::State::FINISHED && rf.keep_probe() == 1 && std::isnan(rf.commanded_pit()));
    // A keep step restored running or paused has no stale pit target from an earlier step to defend (or re-send).
    cook::Program k3;
    CHECK(cook::parse_program("pit 250 until food1 >= 60; keep food1 at 140 until after 2h; hold 200", probes, true, k3, err));
    cook::ProgramRunner rk;
    rk.load(k3);
    rk.restore(1, 10, 100, true);
    CHECK(rk.state() == cook::ProgramRunner::State::RUNNING && rk.keep_probe() == 1 && std::isnan(rk.commanded_pit()));
    rk.restore(0, 10, 100, false);
    CHECK(!std::isnan(rk.commanded_pit()));  // (an ordinary step still has its pit)
    // A sear restored mid-step: Turbo is in effect (restore sends it again); before it and after `turbo off`, not.
    cook::ProgramRunner rt;
    rt.load(k);
    rt.restore(1, 1, 100, true);
    CHECK(rt.turbo_in_effect());
    rt.restore(0, 1, 100, true);
    CHECK(!rt.turbo_in_effect());
    rt.restore(2, 1, 100, true);
    CHECK(!rt.turbo_in_effect());
  }

  // Briefly stepping the target below the current temperature doesn't record a cook.
  {
    cook::Predictor pr;
    pr.set_target(93.0f);
    double t = 0;
    float core = 20;
    for (int i = 0; i < 300; i++, t += 1.0 / 60) {
      core += 0.15f;
      pr.add_sample(t, core, 110.0f, 110.0f);
    }
    pr.set_target(40.0f);  // stepped below for 2 minutes
    for (int i = 0; i < 2; i++, t += 1.0 / 60)
      pr.add_sample(t, core, 110.0f, 110.0f);
    pr.set_target(93.0f);
    for (int i = 0; i < 10; i++, t += 1.0 / 60)
      pr.add_sample(t, core, 110.0f, 110.0f);
    cook::CookRecord rec;
    CHECK(!pr.take_completed(rec));
    CHECK(pr.phase() != cook::Phase::DONE);
  }
  // Pause, resume, then a dropout: the pause isn't counted twice.
  {
    cook::Program pp;
    std::string e2;
    CHECK(cook::parse_program("pit 250 until food1 >= 165 for 30m; pit 275", {"pit", "food1"}, true, pp, e2));
    cook::ProgramRunner rr;
    rr.load(pp);
    rr.start(0);
    cook::RunnerInputs ii;
    ii.temp_c = {120, 80};
    ii.done = ii.stall_started = ii.stall_ended = {false, false};
    for (int m = 0; m <= 20; m++)
      rr.tick(m, ii);
    rr.pause(20, "test");
    rr.resume(80);
    ii.temp_c[1] = NAN;
    rr.tick(81, ii);
    ii.temp_c[1] = 80;
    bool adv = false;
    double at = 0;
    for (int m = 82; m < 200 && !adv; m++)
      if (rr.tick(m, ii).step_changed) {
        adv = true;
        at = m;
      }
    CHECK(adv && at >= 90 && at <= 92);
  }
  // Target lowered 2 minutes after done while the food stays above it: still one record.
  {
    cook::Predictor pr;
    pr.set_target(70.0f);
    double t = 0;
    float core = 20;
    for (int i = 0; i < 400 && core < 72; i++, t += 1.0 / 60) {
      core += 0.15f;
      pr.add_sample(t, core, 110.0f, 110.0f);
    }
    for (int i = 0; i < 2; i++, t += 1.0 / 60)
      pr.add_sample(t, core, 110.0f, 110.0f);
    pr.set_target(69.0f);
    int records = 0;
    cook::CookRecord rec;
    for (int i = 0; i < 12; i++, t += 1.0 / 60) {
      pr.add_sample(t, core, 110.0f, 110.0f);
      if (pr.take_completed(rec))
        records++;
    }
    CHECK(records == 1);
  }
  // Pulling the probe 2 minutes after done still records the cook (once), and unplugging too.
  for (int mode = 0; mode < 2; mode++) {
    cook::Predictor pr;
    pr.set_target(70.0f);
    double t = 0;
    float core = 20;
    for (int i = 0; i < 400 && core < 72; i++, t += 1.0 / 60) {
      core += 0.15f;
      pr.add_sample(t, core, 110.0f, 110.0f);
    }
    for (int i = 0; i < 2; i++, t += 1.0 / 60)
      pr.add_sample(t, core, 110.0f, 110.0f);
    int records = 0;
    cook::CookRecord rec;
    for (int i = 0; i < 20; i++, t += 1.0 / 60) {
      pr.add_sample(t, mode == 0 ? 25.0f : NAN, 110.0f, 110.0f);  // pulled to room temp / unplugged
      if (pr.take_completed(rec))
        records++;
    }
    CHECK(records == 1);
    CHECK(records == 0 || (rec.total_h > 5.0f && rec.total_h < 6.5f));
  }
}

// ---------------------------------------------------------------- fuel gauge, forecast, rest

static void test_fuel() {
  std::printf("fuel\n");
  // A "true" grill that burns 30 % faster than the default k; learn it from start/top-up/end readings.
  cook::FuelGauge g;
  const float cap = g.capacity_kg();
  float true_k = g.k(cook::FuelGauge::BRIQUETTES) * 1.3f;
  for (int cookn = 0; cookn < 3; cookn++) {
    double t = 0;
    float truth = 0.75f * cap;  // started 3/4 full
    g.level(t, 0.75f);
    bool topped = false;
    for (int m = 0; m < 6 * 60; m++, t += 1.0 / 60) {
      float pit = 107, amb = 5, fan = 0.35f;
      truth -= true_k * (pit - amb) * (0.3f + 0.7f * fan) / 60.0f;
      g.update(t, pit, amb, fan);
      if (!topped && m == 3 * 60) {
        // "Added a quarter of a hopper" (exact amount): stays calibratable.
        truth += 0.25f * cap;
        g.add(t, 0.25f);
        topped = true;
      }
    }
    float remaining = truth / cap;
    float est = g.level_fraction();
    std::printf("  cook %d: estimated %.0f%% vs actual %.0f%% before the end reading (k %.4f, true %.4f)\n", cookn + 1,
                100 * est, 100 * remaining, g.k(cook::FuelGauge::BRIQUETTES), true_k);
    if (cookn == 2)
      CHECK(std::fabs(est - remaining) < 0.05f);
    g.end(t, remaining);
  }
  NEAR(g.k(cook::FuelGauge::BRIQUETTES), true_k, true_k * 0.12f);
  // "Topped back up to 1/2" (amount unknown): no calibration from that stretch, estimate continues from 1/2.
  cook::FuelGauge h;
  h.level(0, 0.75f);
  for (int m = 1; m <= 120; m++)
    h.update(m / 60.0, 120, 10, 0.5f);
  float before = h.level_fraction();
  h.refill_to(2.0, 0.5f);
  NEAR(h.level_fraction(), 0.5f, 1e-4);
  CHECK(before < 0.75f && before > 0.4f);
  CHECK(!h.take_k_updated());
  // Hours left and lump vs briquettes are separate.
  h.update(2.5, 120, 10, 0.5f);
  CHECK(h.hours_left() > 1.0f && h.hours_left() < 20.0f);
  h.set_fuel(cook::FuelGauge::LUMP);
  CHECK(h.model_rate(120, 10, 0.5f) != 0);
}

static void test_forecast_and_rest() {
  std::printf("forecast and rest\n");
  int pork = cook::profile_index("Pork shoulder");
  cook::CookHistory hist;
  auto pri = hist.priors(pork, 3.6f, 107.0f, false);
  // Same cook state; a forecast 15 °C colder later should push the finish out.
  auto setup = [&](cook::Predictor &p) {
    p.set_profile(pork);
    p.set_target(93.0f);
    p.set_priors(pri);
    cook::Environment e;
    e.ambient_c = 10;
    p.set_environment(e);
    double t = 0;
    float core = 20;
    for (int i = 0; i < 180; i++, t += 1.0 / 60) {
      core += 0.18f;
      p.add_sample(t, core, 107.0f, 107.0f);
    }
  };
  cook::Predictor a, b;
  setup(a);
  setup(b);
  b.set_ambient_forecast({{0, 10}, {120, 0}, {240, -5}, {720, -5}});
  auto pa = a.predict({}, 107.0f), pb = b.predict({}, 107.0f);
  std::printf("  ETA %.0f min (steady) vs %.0f min (colder forecast)\n", pa.minutes, pb.minutes);
  CHECK(pa.valid && pb.valid && pb.minutes > pa.minutes);
  {  // The plan curve: from the food's temperature now to the target, never falling, one point per step.
    auto c = a.forecast_curve({}, 107.0f, 10);
    CHECK(c.size() >= 3);
    NEAR(c.front(), 20.0f + 0.18f * 180, 0.5f);
    CHECK(c.back() >= a.target() - 0.5f);
    bool up = true;
    for (size_t i = 1; i < c.size(); i++) up = up && c[i] >= c[i - 1] - 0.01f;
    CHECK(up);
    CHECK(std::fabs(float(c.size() - 1) * 10.0f - pa.minutes) <= 10.0f);  // as long as the prediction
  }

  // Rest coach: pull, carryover peak, then cooling towards room temperature.
  cook::Predictor r;
  r.set_profile(pork);
  r.set_target(93.0f);
  r.set_priors(pri);
  NEAR(r.pull_at(), 93.0f - pri.carryover_c, 0.01f);
  double t = 0;
  float core = 60;
  for (int i = 0; i < 240; i++, t += 1.0 / 60) {
    core = std::min(91.0f, core + 0.2f);
    r.add_sample(t, core, 107.0f, 107.0f);
  }
  r.set_pulled(t, true);
  CHECK(r.phase() == cook::Phase::RESTING);
  // Pulled at "pull at", below the target: the cook is still recorded and the rest belongs to it.
  {
    cook::CookRecord pr;
    CHECK(r.take_completed(pr));
    NEAR(pr.target_c, 93.0f, 0.01f);
    CHECK(pr.total_h > 0);
    CHECK(r.rest_has_record());
  }
  float rest_before = r.rest_minutes_to(65.0f, 21.0f);
  // coast up 2.5 °C over 15 min, then Newton cooling with k = 0.4/h
  float peak = core + 2.5f;
  for (int i = 0; i < 90; i++, t += 1.0 / 60) {
    float T = i < 15 ? core + 2.5f * i / 15.0f : 21.0f + (peak - 21.0f) * std::exp(-0.4f * (i - 15) / 60.0f);
    r.add_sample(t, T, 30.0f, NAN);
  }
  float carry = 0, k = 0;
  CHECK(r.take_rest_result(carry, k));
  std::printf("  carryover %.1f C, cooling k %.2f/h, rest-to-65C estimate before: %.0f min\n", carry, k, rest_before);
  NEAR(carry, 2.5f, 0.4f);
  NEAR(k, 0.4f, 0.08f);
  float left = r.rest_minutes_to(65.0f, 21.0f);
  CHECK(!std::isnan(left) && left > 0);
  // Toggling "pulled" off and on again doesn't reopen the stored rest result.
  r.set_pulled(t, false);
  r.set_pulled(t, true);
  CHECK(!r.rest_has_record());
  // A finish pending commit survives a source switch (end_cook), then the slot starts afresh.
  {
    cook::Predictor q;
    q.set_profile(pork);
    q.set_target(70.0f);
    q.set_priors(pri);
    double tq = 0;
    float cq = 30;
    for (int i = 0; i < 137; i++, tq += 1.0 / 60) {  // done at ~134: still within the 5-min commit window
      cq = std::min(71.0f, cq + 0.3f);
      q.add_sample(tq, cq, 107.0f, 107.0f);
    }
    CHECK(q.phase() == cook::Phase::DONE);
    cook::CookRecord qr;
    CHECK(!q.take_completed(qr));  // not committed yet
    q.end_cook();
    CHECK(q.take_completed(qr));
    CHECK(q.phase() == cook::Phase::NO_PROBE);
  }
  // History learns carryover for the next similar cook.
  cook::CookRecord rec;
  rec.profile = uint8_t(pork);
  rec.weight_kg = 3.6f;
  rec.pit_c = 107;
  rec.k_pre = 0.2f;
  uint32_t seq = hist.add(rec);
  CHECK(hist.set_rest(seq, 5.0f, 0.4f));
  auto pri2 = hist.priors(pork, 3.6f, 107.0f, false);
  CHECK(pri2.carryover_c > pri.carryover_c);
  CHECK(pri2.rests == 1 && pri.rests == 0);
}

static void test_wifi_setup() {
  std::printf("grill wi-fi setup messages\n");
  using namespace g980proto;
  // Scan result: ssid "Grill-Net", bssid 11:22:33:44:55:66, security 2, signal 44, flags 0.
  std::vector<uint8_t> n = {0x00, 0x10, 0x00, 0x00, 9};
  for (char c : std::string("Grill-Net"))
    n.push_back(uint8_t(c));
  for (uint8_t b : {0x11, 0x22, 0x33, 0x44, 0x55, 0x66})
    n.push_back(b);
  n.push_back(2);
  n.push_back(44);
  n.push_back(0);
  WifiScanResult r;
  CHECK(parse_wifi_scan_result(n.data(), n.size(), r));
  CHECK(r.ssid == "Grill-Net" && r.bssid[0] == 0x11 && r.bssid[5] == 0x66 && r.security == 2 && r.signal == 44);
  CHECK(!parse_wifi_scan_result(n.data(), n.size() - 1, r));  // truncated
  n[1] = 0x19;
  CHECK(!parse_wifi_scan_result(n.data(), n.size(), r));      // a status frame, not a scan result
  // Credentials: 01 00 [len] bssid 01 [pass_len] pass
  std::vector<uint8_t> m;
  CHECK(build_wifi_credentials(r.bssid, "secret12", m));
  std::vector<uint8_t> want = {0x01, 0x00, 16, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x01, 8,
                               's', 'e', 'c', 'r', 'e', 't', '1', '2'};
  CHECK(m == want);
  CHECK(!build_wifi_credentials(r.bssid, std::string(64, 'x'), m));  // WPA2 passwords are at most 63
}

static void test_sources_and_upgrade() {
  std::printf("h5198 / fuel idle gap / record layout\n");
  // H5198 (layout per govee-ble; synthetic packets shaped like a real unit's 20-byte manufacturer data).
  {
    // Probes 1 & 2 (type 0x41): probe 1 at 80.00 C, high alarm 93.00 C, no low alarm; probe 2 unplugged.
    uint8_t a[20] = {0x10, 0x20, 0x00, 0x02, 0x01, 0xAA, 0x41, 0x80,
                     0x1F, 0x40, 0x24, 0x54, 0xFF, 0xFF,   // probe A: temp, high, low
                     0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};  // probe B: unplugged
    auto ra = h5198::decode(a, sizeof(a));
    CHECK(ra.first_probe == 0);
    NEAR(ra.temp_c[0], 80.0f, 0.001f);
    NEAR(ra.alarm_high_c[0], 93.0f, 0.001f);
    CHECK(std::isnan(ra.alarm_low_c[0]));
    CHECK(std::isnan(ra.temp_c[1]) && std::isnan(ra.alarm_high_c[1]));
    // Every type byte variant for probes 1&2 and 3&4.
    for (uint8_t t : {1, 65, 129, 193}) {
      a[6] = t;
      CHECK(h5198::decode(a, sizeof(a)).first_probe == 0);
    }
    for (uint8_t t : {2, 66, 130, 194}) {
      a[6] = t;
      CHECK(h5198::decode(a, sizeof(a)).first_probe == 2);
    }
    // Probe 4 (second of 3&4) at 25.00 C; 0.00 C is a real reading, not "unplugged".
    uint8_t b[20] = {0};
    b[6] = 0xC2;
    b[14] = 0x09;
    b[15] = 0xC4;
    auto rb = h5198::decode(b, sizeof(b));
    CHECK(rb.first_probe == 2);
    NEAR(rb.temp_c[0], 0.0f, 0.001f);
    NEAR(rb.temp_c[1], 25.0f, 0.001f);
    b[6] = 0x03;
    CHECK(h5198::decode(b, sizeof(b)).first_probe == -1);  // not a probe packet
    CHECK(h5198::decode(b, 16).first_probe == -1);         // wrong length
  }

  // Fuel: a check after the grill sat cold for hours (top-ups between cooks) must not teach the burn rate.
  cook::FuelGauge g;
  float k0 = g.k(cook::FuelGauge::BRIQUETTES);
  g.level(0, 1.0f);
  for (int m = 0; m <= 180; m++)
    g.update(m / 60.0, 110, 15, 0.5f);  // 3 h cooking
  for (int m = 181; m <= 60 * 15; m += 10)
    g.update(m / 60.0, 25, 15, 0);  // overnight: off, a little warmer than outside (sun, the house wall)
  g.level(15.0, 0.75f);  // "started at 3/4" next morning, after an unreported top-up
  CHECK(g.k(cook::FuelGauge::BRIQUETTES) == k0);
  CHECK(!g.take_k_updated());

  // Fuel: a 2 h grill-link dropout mid-cook must not teach a higher burn rate.
  {
    cook::FuelGauge f;
    float k0 = f.k(cook::FuelGauge::BRIQUETTES);
    f.level(0, 1.0f);
    for (int m = 1; m <= 360; m++)
      f.update(m / 60.0, (m > 120 && m <= 240) ? NAN : 110.0f, 15, 0.5f);
    float est = f.level_fraction();
    f.level(6.0, est - 0.15f);  // real fire burned more while unseen
    CHECK(f.k(cook::FuelGauge::BRIQUETTES) == k0);
    // A short dropout is bridged by the last rate: the gauge keeps falling.
    cook::FuelGauge g2;
    g2.level(0, 1.0f);
    for (int m = 1; m <= 60; m++)
      g2.update(m / 60.0, 110.0f, 15, 0.5f);
    float before = g2.level_fraction();
    for (int m = 61; m <= 70; m++)
      g2.update(m / 60.0, NAN, 15, 0.5f);
    CHECK(g2.level_fraction() < before);
    // ...but not for hours with the grill off.
    for (int m = 71; m <= 600; m += 5)
      g2.update(m / 60.0, NAN, 15, 0.5f);
    float off = g2.level_fraction();
    for (int m = 605; m <= 900; m += 5)
      g2.update(m / 60.0, NAN, 15, 0.5f);
    CHECK(g2.level_fraction() == off);
  }

  // 0.1.x records are the first 48 bytes of today's.
  CHECK(offsetof(cook::CookRecord, carryover_c) == 48);
  CHECK(sizeof(cook::CookRecord) == 56);
}

static void test_pin_auth() {
  using namespace pinauth;
  auto hex = [](const Digest &d) { return to_hex(d.data(), d.size()); };
  // Published vectors: FIPS 180-2, RFC 4231 case 1, RFC 7914 / PBKDF2-HMAC-SHA256.
  CHECK(hex(sha256((const uint8_t *) "abc", 3)) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  uint8_t k[20];
  memset(k, 0x0b, 20);
  CHECK(hex(hmac_sha256(k, 20, (const uint8_t *) "Hi There", 8)) ==
        "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
  uint8_t out[32];
  pbkdf2_sha256((const uint8_t *) "password", 8, (const uint8_t *) "salt", 4, 1, out, 32);
  CHECK(to_hex(out, 32) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
  pbkdf2_sha256((const uint8_t *) "password", 8, (const uint8_t *) "salt", 4, 4096, out, 32);
  CHECK(to_hex(out, 32) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");

  CHECK(pin_problem("12345") != "");    // too short
  CHECK(pin_problem("123456") != "");   // sequence
  CHECK(pin_problem("111111") != "");   // repeated
  CHECK(pin_problem("482913") == "");

  uint32_t clock = 1000;
  uint8_t seed = 1;
  Guard g([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = seed++; }, [&]() { return clock; });
  CHECK(!g.pin_set());
  CHECK(g.login("482913") == "");                // no PIN yet: nothing to log in to
  CHECK(g.set_pin("482913", "") == "");
  CHECK(g.pin_set());
  // Only salt + hash are stored, never the PIN.
  CHECK(memmem(&g.stored(), sizeof(Stored), "482913", 6) == nullptr);
  std::string t = g.login("482913");
  CHECK(t.size() == 64 && g.check(t) && !g.check(std::string(64, '0')));
  // Changing needs the current PIN, and logs everyone out.
  CHECK(g.set_pin("739215", "000000") != "");
  CHECK(g.set_pin("739215", "482913") == "");
  CHECK(!g.check(t));
  // Five wrong PINs: locked 30 s, then doubling; a right PIN during the lockout is refused.
  for (int i = 0; i < 4; i++) CHECK(g.login("999999") == "" && g.locked_for() == 0);
  CHECK(g.login("999999") == "" && g.locked_for() == 30);
  CHECK(g.login("739215") == "");
  clock += 31000;
  CHECK(g.login("999999") == "" && g.locked_for() == 60);
  clock += 61000;
  t = g.login("739215");
  CHECK(t.size() == 64 && g.locked_for() == 0);
  // Sessions last a week from their last use.
  clock += SESSION_MS - 3600UL * 1000;
  CHECK(g.check(t));
  clock += SESSION_MS + 3600UL * 1000;
  CHECK(!g.check(t));
  // Sessions survive a restart: saved, then restored into a new Guard (12 h from then); junk is ignored.
  t = g.login("739215");
  uint32_t gen = g.generation();
  std::string t2 = g.login("739215");
  CHECK(g.generation() != gen && g.tokens().size() == 2);
  Guard g2([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = seed++; }, [&]() { return clock; });
  g2.load(g.stored());
  g2.restore({t, t2, "not-a-token", std::string(64, 'Z')});
  CHECK(g2.check(t) && g2.check(t2) && g2.tokens().size() == 2);
  gen = g2.generation();
  g2.logout(t);
  CHECK(!g2.check(t) && g2.check(t2) && g2.generation() != gen);
  // A controller up for more than 24.8 days (millis() past 2^31) that never had a wrong PIN isn't "locked".
  {
    uint32_t c2 = 0x80000100u;
    uint8_t sd = 7;
    Guard g3([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c2; });
    CHECK(g3.set_pin("482913", "") == "");
    CHECK(g3.locked_for() == 0 && g3.login("482913").size() == 64);
    for (int i = 0; i < 5; i++) g3.login("999999");
    CHECK(g3.locked_for() == 30);
    c2 += 31000;
    CHECK(g3.locked_for() == 0 && g3.login("482913").size() == 64);
    c2 += 0x80000000u;  // the old lockout time comes round again: still not locked
    CHECK(g3.locked_for() == 0);
    CHECK(g3.new_session().size() == 64);
  }
  // Recovery clears everything.
  g.clear();
  CHECK(!g.pin_set() && g.login("739215") == "");

  // The first PIN: whenever none is set (1.4.2: no 15-minute window any more).
  {
    uint32_t c = 5000;
    uint8_t sd = 3;
    Guard f([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(f.first_pin_for() == 1);
    c += 3UL * 24 * 3600 * 1000;
    f.tick();
    CHECK(f.first_pin_for() == 1 && f.set_pin("482913", "") == "" && f.pin_set());
    CHECK(f.first_pin_for() == 0);
    // Changing it later needs only the current PIN, whenever.
    c += 3600 * 1000;
    f.tick();
    CHECK(f.set_pin("739215", "482913") == "");
  }

  // Lockout per client: one machine's wrong PINs don't lock another out; not-a-PIN isn't counted.
  {
    uint32_t c = 1000;
    uint8_t sd = 9;
    Guard h([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(h.set_pin("482913", "") == "");
    for (int i = 0; i < 20; i++) CHECK(h.login("", "10.0.0.66") == "" && h.login("12", "10.0.0.66") == "");
    CHECK(h.login(std::string(40, '9'), "10.0.0.66") == "");
    CHECK(h.locked_for("10.0.0.66") == 0);
    CHECK(h.set_pin("739215", "", "10.0.0.66") != "" && h.locked_for("10.0.0.66") == 0);
    for (int i = 0; i < 5; i++) h.login("999999", "10.0.0.66");
    CHECK(h.locked_for("10.0.0.66") == 30);
    CHECK(h.login("482913", "10.0.0.66") == "");             // locked: even the right PIN waits
    CHECK(h.locked_for("10.0.0.7") == 0 && h.login("482913", "10.0.0.7").size() == 64);
    c += 31000;
    h.tick();
    CHECK(h.locked_for("10.0.0.66") == 0);
    h.login("999999", "10.0.0.66");
    CHECK(h.locked_for("10.0.0.66") == 60);                  // still doubling
    c += 61000;
    CHECK(h.login("482913", "10.0.0.66").size() == 64);      // a right PIN resets it
    h.login("999999", "10.0.0.66");
    CHECK(h.locked_for("10.0.0.66") == 0);
    // A quiet day forgets a client's wrong PINs.
    for (int i = 0; i < 3; i++) h.login("999999", "10.0.0.5");
    c += 25UL * 3600 * 1000;
    h.tick();
    h.login("999999", "10.0.0.5");
    h.login("999999", "10.0.0.5");
    CHECK(h.locked_for("10.0.0.5") == 0);
    // Only CLIENTS are remembered: a new one replaces the least recent that isn't locked out.
    for (int i = 0; i < 5; i++) h.login("999999", "10.0.0.66");
    CHECK(h.locked_for("10.0.0.66") == 30);
    for (int k = 0; k < 10; k++) {
      c += 10;
      h.login("999999", "10.0.1." + std::to_string(k));
    }
    CHECK(h.locked_for("10.0.0.66") == 30);  // the locked client wasn't dropped to make room
  }

  // Everyone together: 50 wrong PINs an hour, then everyone waits; each is forgiven after 72 s.
  {
    uint32_t c = 0x7fffff00u;  // across the 2^31 boundary too
    uint8_t sd = 11;
    Guard e([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(e.set_pin("482913", "") == "");
    // 3 each from more clients than are remembered (CLIENTS): none locked, and once one is dropped to make room, the
    // backstop holds everyone (a guesser forgotten can't be told from a new client).
    for (int k = 0; k < 49; k++) e.login("999999", "192.168.1." + std::to_string(k / 3));
    CHECK(e.locked_for("192.168.1.200") == 0 && e.locked_for("192.168.1.3") == 0);
    e.login("999999", "192.168.1.100");
    CHECK(e.locked_for("192.168.1.200") == 72 && e.locked_for("fe80::1") == 72);
    CHECK(e.login("482913", "192.168.1.200") == "");         // the backstop holds even the right PIN
    c += 73000;
    CHECK(e.locked_for("192.168.1.200") == 0);
    e.login("999999", "192.168.1.101");                       // 50 outstanding again: about another 72 s
    CHECK(e.locked_for("192.168.1.200") == 71);
    c += 3700UL * 1000;                                       // an hour later all are forgiven
    e.tick();
    for (int k = 0; k < 40; k++) e.login("999999", "192.168.2." + std::to_string(k / 4));
    CHECK(e.locked_for("192.168.1.200") == 0 && e.login("482913", "192.168.1.200").size() == 64);
    e.clear();
    CHECK(e.locked_for("192.168.2.0") == 0);
  }
  // The address that last logged in with the right PIN isn't held when guessers overflow the client list.
  {
    uint32_t c = 1000;
    uint8_t sd = 21;
    Guard e([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(e.set_pin("482913", "") == "");
    CHECK(e.login("482913", "10.0.0.5").size() == 64);  // the owner's phone
    for (int k = 0; k < 50; k++) e.login("999999", "192.168.1." + std::to_string(k / 3));
    CHECK(e.locked_for("192.168.1.250") > 0);               // anyone else waits
    CHECK(e.locked_for("10.0.0.5") == 0 && e.login("482913", "10.0.0.5").size() == 64);
    // ...and after a restart too: the controller keeps that address and gives it back (Guard::set_trusted).
    Guard f([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    f.load(e.stored());
    f.set_trusted(e.trusted());
    for (int k = 0; k < 50; k++) f.login("999999", "192.168.1." + std::to_string(k / 3));
    CHECK(e.trusted() == "10.0.0.5" && f.locked_for("192.168.1.250") > 0 && f.locked_for("10.0.0.5") == 0);
    // A PIN cleared or replaced (a new owner, say): no address stays trusted.
    f.clear();
    CHECK(f.trusted().empty());
    e.replace_pin("771204");
    CHECK(e.trusted().empty());
  }

  // Home Assistant sets or replaces the PIN whenever (no window, no current PIN), with the same rules; every session
  // and lockout ends; "" clears it.
  {
    uint32_t c = 1000;
    uint8_t sd = 21;
    Guard r([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    c += 16 * 60 * 1000;
    r.tick();
    CHECK(r.first_pin_for() == 1);                                                  // none set: the page can set one
    CHECK(r.replace_pin("12345") == pin_problem("12345") && !r.pin_set());         // too short
    CHECK(r.replace_pin("654321") != "" && r.replace_pin("aaaaaa") != "" && !r.pin_set());  // too easy
    CHECK(r.replace_pin(std::string(33, 'x') + "1") != "" && !r.pin_set());        // too long
    CHECK(r.replace_pin("482913") == "" && r.pin_set() && r.first_pin_for() == 0);
    std::string tok = r.login("482913", "10.0.0.2");
    CHECK(tok.size() == 64 && r.check(tok));
    for (int i = 0; i < 5; i++) r.login("999999", "10.0.0.66");
    CHECK(r.locked_for("10.0.0.66") == 30);
    uint32_t gen = r.generation();
    CHECK(r.replace_pin("739215") == "");                                          // replaced: no current PIN needed
    CHECK(!r.check(tok) && r.generation() != gen && r.locked_for("10.0.0.66") == 0);
    CHECK(r.login("482913", "10.0.0.2") == "" && r.login("739215", "10.0.0.2").size() == 64);
    CHECK(r.replace_pin("12") != "" && r.pin_set());                               // a bad one leaves the PIN as it was
    CHECK(r.replace_pin("") == "" && !r.pin_set() && r.first_pin_for() == 1);      // cleared: open again
  }

  // Two presses within 10 s (the factory reset): the first arms, a second in time confirms, a late one arms again.
  {
    ConfirmTwice ct;
    CHECK(!ct.armed(5000) && !ct.press(5000) && ct.armed(5000));
    CHECK(ct.armed(14999) && ct.press(14999) && !ct.armed(15000));   // confirmed, and disarmed
    CHECK(!ct.press(20000));
    CHECK(!ct.armed(30000) && !ct.press(30000));                      // too late: armed again, not confirmed
    CHECK(ct.press(31000));
    CHECK(!ct.press(0) && ct.press(9999));                          // millis() at 0 still arms
    CHECK(!ct.press(0xFFFFF000u) && ct.press(0x00001000u));           // across millis() wrapping
    ct.press(100);
    ct.cancel();
    CHECK(!ct.armed(200));
  }
  printf("pin auth ok\n");
}

static bool flag_cmd_ran = [] {
  CHECK(g980proto::one_flag_command(0x0FFF));
  CHECK(g980proto::one_flag_command(0xFF1F));
  CHECK(g980proto::one_flag_command(0xFF0F));
  CHECK(g980proto::one_flag_command(0xF1FF));
  CHECK(!g980proto::one_flag_command(0x0000));
  CHECK(!g980proto::one_flag_command(0xFFFF));
  CHECK(!g980proto::one_flag_command(0x0F0F));
  CHECK(!g980proto::one_flag_command(0xFF2F));
  return true;
}();

static void test_local_url() {
  std::printf("local only: which hosts count as the home network\n");
  using local_url::is_local;
  CHECK(is_local("http://192.168.1.20/topic") && is_local("https://10.0.0.5:8443/x") && is_local("http://172.16.4.1/"));
  CHECK(is_local("http://nas.local/") && is_local("http://ntfy.lan:80/") && is_local("http://nas/") &&
        is_local("http://box.home.arpa/"));
  CHECK(!is_local("https://ntfy.sh/topic") && !is_local("https://api.open-meteo.com/v1") && !is_local("http://8.8.8.8/"));
  CHECK(!is_local("http://172.32.0.1/") && !is_local("http://192.169.0.1/"));
  // The reviewer's bypasses: credentials, a bare number (8.8.8.8 as one integer), octal, IPv6, no scheme.
  CHECK(!is_local("http://nas:pw@ntfy.sh/") && !is_local("http://user@192.168.1.2/"));
  CHECK(!is_local("http://134744072/") && !is_local("http://010.0.0.1/") && !is_local("http://10.0.0/"));
  CHECK(!is_local("http://[fd00::1]/") && !is_local("192.168.1.2/x") && !is_local(std::string("http://nas\0.evil.com/", 22)));
}

// A label photo is far longer than the JSON library's longest string (65,535 characters), so it's read from the
// page's request and put into the provider's request by hand.
static void test_ai_photo() {
  std::printf("AI label photo: read from the page, put into the request\n");
  const std::string photo(360000, 'A');
  CHECK(ai_photo::from_request("{\"image\":\"" + photo + "\"}") == photo);
  CHECK(ai_photo::from_request("{ \"image\" : \"abc+/=\" }") == "abc+/=");
  CHECK(ai_photo::from_request("{\"image\":12}").empty() && ai_photo::from_request("{}").empty() &&
        ai_photo::from_request("{\"image\":\"abc").empty());
  std::string req = std::string("{\"data\":\"") + ai_photo::SLOT + "\",\"text\":\"What is in this photo?\"}";
  CHECK(ai_photo::put(req, photo) && req == "{\"data\":\"" + photo + "\",\"text\":\"What is in this photo?\"}");
  CHECK(ai_photo::is_base64("QUJD") && ai_photo::is_base64("QUI=") && ai_photo::is_base64("QQ==") && ai_photo::is_base64(std::string(400, 'A')));
  CHECK(!ai_photo::is_base64("") && !ai_photo::is_base64("QUJ") && !ai_photo::is_base64("Q===") && !ai_photo::is_base64("QU=D") &&
        !ai_photo::is_base64("QUJ\"") && !ai_photo::is_base64("QU\\D") && !ai_photo::is_base64("QU D"));
  std::string none = "{}";
  CHECK(!ai_photo::put(none, photo) && none == "{}");
}

// An AI program's notifications go to the phone: no links in them, bare domains included.
static void test_links() {
  std::printf("links in an AI program's text\n");
  for (const char *t : {"see https://x.test", "http:x", "ftp://a", "www.example", "example.co/x", "go to Example.com.",
                        "smoke.shop", "my-site.co.uk/path"})
    CHECK(links::has_link(t));
  for (const char *t : {"Pork is done - rest it", "pit 225 until food1 >= 195", "2.5h on the grill", "225.0F", "e.g. wrap it",
                        "U.S. units", "Rest 1.5 h.", "a.m.", "Wrap at 165F.Then hold", "v2.0 plan"})
    CHECK(!links::has_link(t));
  // The cases the Home Assistant package's regex must agree on (tests/link_cases.txt; run from tests/).
  std::ifstream f("link_cases.txt");
  CHECK(f.good());
  std::string line;
  int n = 0;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    const bool want = line[0] == '1';
    const std::string text = line.substr(2);
    if (links::has_link(text) != want) std::printf("  link case wrong: %s\n", line.c_str());
    CHECK(links::has_link(text) == want);
    n++;
  }
  CHECK(n >= 30);
}

// A Telegram token is saved only in its own shape (it goes into the request's address).
static void test_telegram_token() {
  std::printf("telegram token shape\n");
  CHECK(tgtoken::telegram_token_ok("123456789:AAH-x_9kQ"));
  for (const char *t : {"123456: ABCdef", "abc:def", ":abc", "123456:", "123456", "123/456:abc", "12:ab cd", "12:ab%20cd"})
    CHECK(!tgtoken::telegram_token_ok(t));
}

// The grill photo the controller keeps (components/standalone/photo_core.h): what counts as a photo, where Home
// Assistant's may be fetched from, and its trip to a paired unit in pieces.
static void test_grill_photo() {
  using namespace photo_core;
  CHECK(std::string(image_type(std::string("\xff\xd8\xff\xe0 jpeg", 9))) == "image/jpeg");
  CHECK(std::string(image_type(std::string("\x89PNG\r\n\x1a\n....", 12))) == "image/png");
  CHECK(std::string(image_type(std::string("RIFF\x10\0\0\0WEBPVP8 xxxx", 20))) == "image/webp");
  CHECK(image_type("<svg onload=alert(1)>") == nullptr && image_type("<html>") == nullptr && image_type("") == nullptr);
  CHECK(image_type(std::string("\xff\xd8", 2)) == nullptr);
  // Only Home Assistant's photo path, only on the home network, nothing that could send the request elsewhere.
  const std::string P = "/api/smoker/grill_photo/image/0123456789abcdef0123456789abcdef?v=1";
  CHECK(ha_url_ok("http://192.168.1.20:8123" + P));
  CHECK(ha_url_ok("https://homeassistant.local:8123" + P));
  CHECK(ha_url_ok("http://homeassistant:8123" + P));
  CHECK(!ha_url_ok("https://ha.example.com" + P));                    // outside the home network
  CHECK(!ha_url_ok("http://192.168.1.20:8123/local/smoker/grill.png"));  // not the photo's path
  CHECK(!ha_url_ok("http://192.168.1.20:8123/api/states"));
  CHECK(!ha_url_ok("http://user:pw@192.168.1.20:8123" + P));           // credentials
  CHECK(!ha_url_ok("http://evil.com@192.168.1.20" + P));
  CHECK(!ha_url_ok("ftp://192.168.1.20" + P) && !ha_url_ok("file:///api/smoker/grill_photo/image/x"));
  CHECK(!ha_url_ok("http://192.168.1.20:8123" + P + " x") && !ha_url_ok("http://192.168.1.20:8123" + P + "#a"));
  CHECK(!ha_url_ok("http://192.168.1.20:8123" + P + std::string(300, 'a')));
  CHECK(!ha_url_ok("http://192.168.1.20\\@evil.com" + P));
  CHECK(ha_url_ok("http://192.168.1.20:8123" + P + "&c=2&size=small"));
  CHECK(ha_url_ok("http://192.168.1.20:8123/api/smoker/grill_photo/image/0123456789abcdef0123456789abcdef"));
  CHECK(!ha_url_ok("http://evil.com?x=@192.168.1.20" + P));             // '?' before the path
  CHECK(!ha_url_ok("http://evil.com?.local" + P) && !ha_url_ok("http://evil.com#.local" + P));
  CHECK(!ha_url_ok("http://192.168.1.20:8123/api/smoker/grill_photo/image/../../states"));  // dot segments
  CHECK(!ha_url_ok("http://192.168.1.20:8123/api/smoker/grill_photo/image/%2e%2e/x"));
  CHECK(!ha_url_ok("http://192.168.1.20:8123/api/smoker/grill_photo/image/0123456789abcdef0123456789abcdef/x"));
  CHECK(!ha_url_ok("http://192.168.1.20:8123/api/smoker/grill_photo/image/0123456789ABCDEF0123456789abcdef"));
  CHECK(!ha_url_ok("http://192.168.1.20:8123" + P + "&next=http://x"));  // only v, c and size
  CHECK(!ha_url_ok("http://192.168.1.20:8123" + P + "&v=1/../x") && !ha_url_ok("http://192.168.1.20:8123" + P + "&"));
  CHECK(!ha_url_ok("http://192.168.1.20:80a" + P) && !ha_url_ok("http://192.168.1.20:" + P));
  CHECK(!ha_url_ok("http://192.168.1.20;evil" + P) && !ha_url_ok("http://" + P));
  CHECK(!ha_url_ok("http://0x08080808" + P) && !ha_url_ok("http://0X7f000001" + P));  // lwIP reads these as addresses
  CHECK(!ha_url_ok("http://0x08080808:8123" + P) && !ha_url_ok("http://8a" + P));
  // In pieces and back, in any order; checked whole; a piece that lies about itself is refused.
  std::string photo = "\xff\xd8\xff";
  for (int i = 0; photo.size() < 30000; i++) photo += char((i * 131) & 0xff);
  const uint32_t id = fnv(photo), n = pieces_for(uint32_t(photo.size()));
  CHECK(n == 3);
  std::vector<std::string> ps(n);
  for (uint32_t k = 0; k < n; k++) CHECK(piece(photo, id, true, k, ps[k]) && ps[k].size() <= HEADER + PIECE);
  std::string extra;
  CHECK(!piece(photo, id, true, n, extra));
  Assembler a;
  CHECK(a.add(2, ps[2], 0) == 0 && a.add(0, ps[0], 0) == 0 && a.add(1, ps[1], 0) == 1);
  CHECK(a.from_ha == 1 && !a.removed && a.take() == photo);
  CHECK(a.add(0, ps[0], id) == 0 && a.have == 0);  // already here: nothing to do
  CHECK(a.add(1, ps[0], 0) == -1);                 // piece 0 offered as piece 1
  std::string bad = ps[1];
  bad[20] ^= 1;  // a bit changed on the way
  Assembler b;
  CHECK(b.add(0, ps[0], 0) == 0 && b.add(1, bad, 0) == 0 && b.add(2, ps[2], 0) == -1);
  std::string lie = ps[0];
  lie[8] = char(0xff); lie[9] = char(0xff); lie[10] = char(0x0f);  // claims about 1 MB
  CHECK(Assembler().add(0, lie, 0) == -1);
  CHECK(Assembler().add(0, ps[0].substr(0, ps[0].size() - 1), 0) == -1);  // short
  CHECK(Assembler().add(0, "", 0) == -1 && Assembler().add(0, std::string(12, '\0'), 0) == -1);
  // Not a photo, even with the right check: refused.
  std::string html = "<html><script>x</script></html>";
  std::string hp;
  CHECK(piece(html, fnv(html), false, 0, hp) && Assembler().add(0, hp, 0) == -1);
  // No photo: piece 0 alone says so.
  std::string none;
  CHECK(piece("", 0, false, 0, none) && none.size() == HEADER && !piece("", 0, false, 1, none));
  piece("", 0, false, 0, none);
  Assembler c;
  CHECK(c.add(0, none, id) == 1 && c.removed);
  // The largest photo fits in the paired link's sealed frame (16 KB) with room to spare.
  CHECK(HEADER + PIECE + 64 < 16384 && pieces_for(MAX) <= 31);
  printf("grill photo ok\n");
}

int main() {
  test_local_url();
  test_grill_photo();
  test_links();
  test_telegram_token();
  test_ai_photo();
  test_pin_auth();
  test_protocol();
  test_wifi_setup();
  test_sources_and_upgrade();
  test_program();
  test_regressions();
  test_fuel();
  test_forecast_and_rest();
  test_predictor();
  if (failures) {
    std::printf("\n%d check(s) FAILED\n", failures);
    return 1;
  }
  std::printf("\nall tests passed\n");
  return 0;
}

// ---------------------------------------------------------------- link security (BLE takeover, credentials, grill IP,
// link cross-check, Wi-Fi scan limits, H5198 plausibility). Runs before main() through a static initialiser so this
// section stays self-contained at the end of the file (failures are counted by main()).

static void test_link_security() {
  std::printf("link security\n");
  using namespace g980proto;
  const uint64_t GRILL = 0xA4C138001122ull, FAKE = 0x112233445566ull, OTHER = 0xA4C138009999ull;
  const uint32_t MIN = 60000;

  // --- Who gets the Wi-Fi password.
  CredentialCheck c;
  c.peer = GRILL;
  c.remembered = GRILL;
  c.remembered_at_boot = true;
  c.now = 5 * MIN;
  c.status_on_link = true;
  c.rssi = -60;
  CHECK(credentials_refusal(c).empty());           // the grill remembered before this boot
  { CredentialCheck d = c; d.peer = 0; CHECK(!credentials_refusal(d).empty()); }
  { CredentialCheck d = c; d.peer = FAKE; CHECK(!credentials_refusal(d).empty()); }  // someone else
  { CredentialCheck d = c; d.status_on_link = false; CHECK(!credentials_refusal(d).empty()); }
  { CredentialCheck d = c; d.rssi = -80; CHECK(credentials_refusal(d).find("weak") != std::string::npos); }
  { CredentialCheck d = c; d.rssi = 0; CHECK(credentials_refusal(d).empty()); }  // RSSI unknown: not held against it
  { CredentialCheck d = c; d.remembered = 0; CHECK(!credentials_refusal(d).empty()); }  // nothing remembered yet
  {
    // Remembered this boot: only after 10 minutes.
    CredentialCheck d = c;
    d.remembered_at_boot = false;
    d.remembered_at = 3 * MIN;
    d.now = 8 * MIN;
    std::string why = credentials_refusal(d);
    CHECK(why.find("5 min") != std::string::npos);
    d.now = 13 * MIN;
    CHECK(credentials_refusal(d).empty());
    d.remembered_at = 0xFFFFFFFFu - MIN;  // across the millis() wrap
    d.now = 2 * MIN;
    CHECK(!credentials_refusal(d).empty());
    d.now = 10 * MIN;
    CHECK(credentials_refusal(d).empty());
  }
  {
    // The address set in the YAML: only that one, whatever is remembered.
    CredentialCheck d = c;
    d.fixed = GRILL;
    d.remembered = 0;
    d.remembered_at_boot = false;
    CHECK(credentials_refusal(d).empty());
    d.peer = FAKE;
    d.remembered = FAKE;
    d.remembered_at_boot = true;
    CHECK(!credentials_refusal(d).empty());
  }

  // --- What an advertisement is.
  CHECK(grill_match("Gravity980-1A2B", "Gravity980", false) == GrillMatch::NAME);
  CHECK(grill_match("Gravity980", "Gravity980", false) == GrillMatch::WEAK);
  CHECK(grill_match("Gravity980X", "Gravity980", false) == GrillMatch::WEAK);
  CHECK(grill_match("BLEWIFI APP", "Gravity980", false) == GrillMatch::WEAK);
  CHECK(grill_match("", "Gravity980", true) == GrillMatch::WEAK);
  CHECK(grill_match("Phone", "Gravity980", false) == GrillMatch::NONE);
  CHECK(grill_match("Akorn-77", "Akorn-", false) == GrillMatch::NAME);
  CHECK(grill_match("anything", "", false) == GrillMatch::NONE);

  // --- Who may take the link over.
  TakeoverCheck t;
  t.current = GRILL;
  t.candidate = FAKE;
  t.remembered = GRILL;
  t.match = GrillMatch::NAME;
  t.idle = true;
  t.now = 5 * MIN;
  t.current_seen_at = 0;  // not heard since boot
  CHECK(!may_take_over(t));  // 5 min after boot: the remembered grill still has time to appear
  t.now = 11 * MIN;
  CHECK(may_take_over(t));   // 11 min, never heard: a "Gravity980-" name may take over
  { TakeoverCheck u = t; u.match = GrillMatch::WEAK; CHECK(!may_take_over(u)); }  // never "BLEWIFI APP"/UUID only
  { TakeoverCheck u = t; u.idle = false; CHECK(!may_take_over(u)); }
  { TakeoverCheck u = t; u.wifi_setup_pending = true; CHECK(!may_take_over(u)); }
  { TakeoverCheck u = t; u.current_seen_at = 10 * MIN; CHECK(!may_take_over(u)); }  // heard a minute ago
  { TakeoverCheck u = t; u.current_seen_at = 1 * MIN; CHECK(may_take_over(u)); }    // silent for 10 min
  { TakeoverCheck u = t; u.candidate = GRILL; CHECK(!may_take_over(u)); }
  { TakeoverCheck u = t; u.match = GrillMatch::NONE; CHECK(!may_take_over(u)); }
  {
    // A cancelled connection cleared the address: the remembered grill counts as the current one.
    TakeoverCheck u = t;
    u.current = 0;
    u.now = 2 * MIN;
    CHECK(!may_take_over(u));
  }
  {
    // Nothing remembered or chosen yet: the first grill heard, even a weak match.
    TakeoverCheck u;
    u.candidate = OTHER;
    u.match = GrillMatch::WEAK;
    u.now = 1000;
    CHECK(may_take_over(u));
    u.wifi_setup_pending = true;
    CHECK(!may_take_over(u));
  }
  {
    // Found this boot, not remembered yet: the old minute rule, weak matches included.
    TakeoverCheck u;
    u.current = OTHER;
    u.candidate = FAKE;
    u.match = GrillMatch::WEAK;
    u.idle = true;
    u.now = 20 * MIN;
    u.current_seen_at = 20 * MIN - 30000;
    CHECK(!may_take_over(u));
    u.current_seen_at = 20 * MIN - 61000;
    CHECK(may_take_over(u));
  }

  // --- The grill's reported IP address.
  auto ip = [](unsigned a, unsigned b, unsigned c2, unsigned d) { return (a << 24) | (b << 16) | (c2 << 8) | d; };
  const uint32_t own = ip(192, 168, 1, 20), m24 = 0xFFFFFF00u;
  CHECK(grill_ip_ok(ip(192, 168, 1, 57), own, m24));
  CHECK(grill_ip_ok(ip(192, 168, 1, 57), own, 0));               // mask unknown: /24
  CHECK(!grill_ip_ok(ip(192, 168, 2, 57), own, m24));            // another subnet
  CHECK(grill_ip_ok(ip(192, 168, 2, 57), own, 0xFFFFF800u));     // ...unless the netmask covers it (/21)
  CHECK(!grill_ip_ok(ip(8, 8, 8, 8), ip(8, 8, 8, 1), m24));      // public
  CHECK(!grill_ip_ok(ip(192, 168, 1, 20), own, m24));            // the bridge itself
  CHECK(!grill_ip_ok(ip(192, 168, 1, 0), own, m24));             // network
  CHECK(!grill_ip_ok(ip(192, 168, 1, 255), own, m24));           // broadcast
  CHECK(!grill_ip_ok(ip(192, 168, 1, 57), 0, m24));              // own address unknown
  CHECK(grill_ip_ok(ip(10, 0, 0, 9), ip(10, 0, 0, 2), m24));
  CHECK(grill_ip_ok(ip(172, 20, 3, 9), ip(172, 20, 3, 2), m24));
  CHECK(!grill_ip_ok(ip(172, 32, 3, 9), ip(172, 32, 3, 2), m24));  // 172.32 isn't private
  CHECK(!grill_ip_ok(ip(127, 0, 0, 1), ip(127, 0, 0, 2), m24));

  // --- Wi-Fi and Bluetooth must agree.
  Status a, b;
  CHECK(parse_status(frame(225, 250, 140, 203, TEMP_ABSENT, TARGET_NONE, false, true, false).data(), 16, a));
  CHECK(parse_status(frame(235, 250, 141, 203, TEMP_ABSENT, TARGET_NONE, false, true, false).data(), 16, b));
  CHECK(!statuses_disagree(a, b));  // 10 °F apart: fine
  CHECK(parse_status(frame(245, 250, 141, 203, TEMP_ABSENT, TARGET_NONE, false, true, false).data(), 16, b));
  CHECK(statuses_disagree(a, b));   // 20 °F apart
  CHECK(parse_status(frame(225, 275, 140, 203, TEMP_ABSENT, TARGET_NONE, false, true, false).data(), 16, b));
  CHECK(statuses_disagree(a, b));   // pit targets differ
  CHECK(parse_status(frame(225, 250, 140, TARGET_NONE, TEMP_ABSENT, TARGET_NONE, false, true, false).data(), 16, b));
  CHECK(statuses_disagree(a, b));   // a food target only on one
  LinkCrossCheck x;
  CHECK(!x.update(true, 0));        // millis() 0 still starts the timer
  CHECK(!x.update(true, 29999));
  CHECK(x.update(true, 30000));
  CHECK(!x.update(false, 31000));   // agreeing again resets it
  CHECK(!x.update(true, 32000) && !x.update(true, 61000) && x.update(true, 62000));
  x.reset();
  CHECK(!x.update(true, 0xFFFFFFF0u) && x.update(true, 30000u - 0x10u));  // across the wrap

  // --- Wi-Fi scan results: SSIDs longer than 32 bytes are rejected.
  {
    std::vector<uint8_t> n = {0x00, 0x10, 0x00, 0x00, 33};
    n.insert(n.end(), 33, 'A');
    n.insert(n.end(), 9, 0);
    WifiScanResult r;
    CHECK(!parse_wifi_scan_result(n.data(), n.size(), r));
    n[4] = 32;
    n.pop_back();
    CHECK(parse_wifi_scan_result(n.data(), n.size(), r) && r.ssid.size() == 32);
    CHECK(WIFI_SCAN_MAX == 32);
  }

  // --- H5198: sudden jumps count only once they repeat; a new thermometer is remembered after a steady minute.
  {
    h5198::ProbeFilter f;
    CHECK(f.accept(60.0f, 1000));
    CHECK(f.accept(62.0f, 1500));
    CHECK(!f.accept(110.0f, 2000));  // +48 °C in half a second
    CHECK(f.accept(62.5f, 2500));    // the real probe in between: the jump is forgotten
    CHECK(!f.accept(110.0f, 3000));
    CHECK(!f.accept(110.5f, 3500));
    CHECK(f.accept(111.0f, 4000));   // three in a row: a probe really moved (e.g. into the pit)
    CHECK(f.accept(112.0f, 4500));
    CHECK(f.accept(20.0f, 15000));   // more than 10 s since the last reading: taken
    CHECK(!f.accept(NAN, 15500));    // unplugged: also a jump
    CHECK(!f.accept(NAN, 16000));
    CHECK(f.accept(NAN, 16500));
    CHECK(!f.accept(85.0f, 17000));  // plugged into hot meat: after 3 packets
    CHECK(!f.accept(85.0f, 17200));
    CHECK(f.accept(85.1f, 17400));
    f.reset();
    CHECK(f.accept(200.0f, 17600));  // after a reset the first reading is taken
  }
  {
    using h5198::Candidate;
    Candidate k;
    const uint64_t T1 = 0xA4C1380000AAull, T2 = 0xA4C1380000BBull;
    CHECK(k.heard(T1, 0) == Candidate::USE);
    CHECK(k.heard(T2, 500) == Candidate::IGNORE);  // another one while the first keeps advertising
    for (uint32_t t = 5000; t < 60000; t += 5000)
      CHECK(k.heard(T1, t) == Candidate::USE);
    CHECK(k.heard(T1, 60000) == Candidate::LOCK);
    Candidate k2;
    CHECK(k2.heard(T1, 1000) == Candidate::USE);
    CHECK(k2.heard(T1, 5000) == Candidate::USE);
    CHECK(k2.heard(T2, 20000) == Candidate::USE);  // T1 went quiet: T2 starts over
    CHECK(k2.heard(T1, 21000) == Candidate::IGNORE);
    CHECK(k2.heard(T2, 75000) == Candidate::USE);  // T2 quiet for 55 s: dropped, then heard again...
    CHECK(k2.address() == T2);
    for (uint32_t t = 80000; t < 135000; t += 5000)
      CHECK(k2.heard(T2, t) == Candidate::USE);    // ...and its minute restarted at 75 s
    CHECK(k2.heard(T2, 135000) == Candidate::LOCK);
  }
  std::printf("link security ok\n");
}
static const bool link_security_ran = (test_link_security(), true);

// ---------------------------------------------------------------- security fixes (sessions, backstop, grill trust)
static void test_security_fixes() {
  using namespace pinauth;
  // Sessions: expired ones are dropped by tick() (not only when a token is checked), so one idle for 24.8+ days (the
  // int32 wrap) or 49.7 days (millis() itself) can't come back.
  {
    uint32_t c = 1000;
    uint8_t sd = 21;
    Guard g([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(g.set_pin("482913", "") == "");
    std::string t = g.login("482913");
    CHECK(t.size() == 64 && g.tokens().size() == 1);
    uint32_t gen = g.generation();
    c += SESSION_MS;  // exactly a week unused
    g.tick();
    CHECK(g.tokens().empty() && g.generation() != gen);
    t = g.login("482913");
    c += 0x80000000u + 5000;  // past the int32 wrap without a tick: still expired
    CHECK(!g.check(t) && g.tokens().empty());
    t = g.login("482913");
    c += 0xFFFFFFFFu - 1000;  // nearly a full millis() wrap: elapsed is still huge, never "fresh"
    g.tick();
    CHECK(g.tokens().empty() && !g.check(t));
  }
  // Kept across a restart with the time it had left, never a fresh 12 h: restarting every few hours doesn't keep an
  // unused session alive.
  {
    uint32_t c = 50000;
    uint8_t sd = 31;
    Guard g([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(g.set_pin("482913", "") == "");
    std::string t = g.login("482913");
    c += 5UL * 3600 * 1000;  // 5 h unused
    auto sv = g.saved();
    CHECK(sv.size() == 1 && sv[0].token == t && sv[0].left_s == SESSION_MS / 1000 - 5 * 3600 && sv[0].epoch_expires == 0);
    uint32_t c2 = 10;  // the restart
    Guard r([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c2; });
    r.load(g.stored());
    r.restore(sv);
    CHECK(r.tokens().size() == 1);
    c2 += 6UL * 3600 * 1000;  // 6 more hours unused: 11 in all
    sv = r.saved();
    CHECK(sv.size() == 1 && sv[0].left_s == SESSION_MS / 1000 - 11 * 3600);
    uint32_t c3 = 10;  // and again
    Guard r2([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c3; });
    r2.load(g.stored());
    r2.restore(sv);
    c3 += SESSION_MS - 11UL * 3600 * 1000;  // a week since it was last used: gone
    r2.tick();
    CHECK(r2.tokens().empty() && !r2.check(t));
    // A saved time longer than a session (tampered, or a bug) is capped; nothing left = not restored.
    Guard r3([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c3; });
    r3.load(g.stored());
    r3.restore(std::vector<SavedSession>{{t, 0xFFFFFFFFu, 0}, {std::string(64, 'a'), 0, 0}});
    CHECK(r3.tokens().size() == 1);
    c3 += SESSION_MS;
    r3.tick();
    CHECK(r3.tokens().empty());
  }
  // With the clock set: the expiry on it survives a restart (the time the controller was off counts too).
  {
    uint32_t c = 1000, epoch = 1800000000u;
    uint8_t sd = 41;
    Guard g([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    g.set_epoch_clock([&]() { return epoch; });
    CHECK(g.set_pin("482913", "") == "");
    std::string t = g.login("482913");
    c += 2UL * 3600 * 1000;
    epoch += 2 * 3600;
    auto sv = g.saved();
    CHECK(sv.size() == 1 && sv[0].left_s == SESSION_MS / 1000 - 2 * 3600 && sv[0].epoch_expires == 1800000000u + SESSION_MS / 1000);
    uint32_t c2 = 5, e2 = 0;  // restarted: the clock isn't set yet
    Guard r([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c2; });
    r.set_epoch_clock([&]() { return e2; });
    r.load(g.stored());
    r.restore(sv);
    CHECK(r.tokens().size() == 1);
    e2 = 1800000000u + SESSION_MS / 1000 + 3600;  // the clock comes back: off past the session's end, so it's over
    r.tick();
    CHECK(r.tokens().empty() && !r.check(t));
    // A session renewed while the clock is set gets a new expiry on it (a week from its last use).
    epoch += 3600;
    t = g.login("482913");
    c += 1000;
    CHECK(g.check(t));
    sv = g.saved();
    CHECK(!sv.empty() && sv.back().token == t);
    CHECK(sv.back().left_s == SESSION_MS / 1000 && sv.back().epoch_expires == epoch + SESSION_MS / 1000);
    // Older firmware's tokens (no time saved) get only what the caller gives them.
    Guard r4([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c2; });
    r4.load(g.stored());
    r4.restore(std::vector<std::string>{t}, 3600);
    c2 += 3600 * 1000;
    r4.tick();
    CHECK(r4.tokens().empty());
  }
  // The backstop: one client (or a few) guessing can't keep the owner out, but they are held.
  {
    uint32_t c = 1000;
    uint8_t sd = 51;
    Guard g([&](uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) b[i] = sd++; }, [&]() { return c; });
    CHECK(g.set_pin("482913", "") == "");
    // Thirteen guessers (fewer than CLIENTS), 4 wrong each (under their own lockout): 52 outstanding.
    for (int k = 0; k < 52; k++) g.login("999999", "10.9.9." + std::to_string(k / 4));
    CHECK(g.locked_for("10.9.9.0") > 0 && g.locked_for("10.9.9.12") > 0);  // the guessers wait
    CHECK(g.locked_for("10.0.0.2") == 0);                     // the owner, with no wrong PINs, doesn't
    CHECK(g.login("482913", "10.0.0.2").size() == 64);
    // A typo of the owner's own: now held by the backstop too, until it drains.
    CHECK(g.login("111222", "10.0.0.3") == "" && g.locked_for("10.0.0.3") > 0);
    c += 3700UL * 1000;
    g.tick();
    CHECK(g.locked_for("10.0.0.3") == 0 && g.login("482913", "10.0.0.3").size() == 64);
  }
  // The grill: a look-alike that takes the link over is a stand-in only. The remembered grill takes it back as soon
  // as it's heard (even while the stand-in is connected), and the stand-in never gets the Wi-Fi password.
  {
    using namespace g980proto;
    const uint64_t MINE = 0xA4C138000001ull, LOOK = 0xA4C138000002ull;
    const uint32_t M = 60000;
    TakeoverCheck t;
    t.current = LOOK;  // taken over earlier
    t.candidate = MINE;
    t.remembered = MINE;
    t.match = GrillMatch::WEAK;
    t.idle = false;
    t.now = 30 * M;
    t.current_seen_at = 30 * M - 1000;
    CHECK(may_take_over(t));                                          // back to the remembered grill, connected or not
    { TakeoverCheck u = t; u.wifi_setup_pending = true; CHECK(!may_take_over(u)); }
    { TakeoverCheck u = t; u.candidate = 0xA4C138000003ull; CHECK(!may_take_over(u)); }  // another stand-in: no
    CredentialCheck c;
    c.peer = LOOK;
    c.remembered = MINE;
    c.remembered_at_boot = true;
    c.now = 60 * M;
    c.status_on_link = true;
    c.rssi = -50;
    CHECK(credentials_refusal(c).find("Forget the grill") != std::string::npos);
    c.peer = MINE;
    CHECK(credentials_refusal(c).empty());
  }
  printf("security fixes ok\n");
}
static const bool security_fixes_ran = (test_security_fixes(), true);

// ---------------------------------------------------------------- the link between two units (components/peer)
#include "../components/peer/peer_core.h"

static std::vector<uint8_t> unhex(const char *h) {
  std::vector<uint8_t> v;
  for (size_t i = 0; h[i] && h[i + 1]; i += 2) {
    unsigned b;
    std::sscanf(h + i, "%2x", &b);
    v.push_back(uint8_t(b));
  }
  return v;
}

static void test_peer() {
  namespace P = esphome::peer;
  // Addresses found over mDNS: home-network ones only.
  CHECK(P::home_v4(192, 168) && P::home_v4(10, 0) && P::home_v4(172, 16) && P::home_v4(172, 31) && P::home_v4(169, 254));
  CHECK(!P::home_v4(8, 8) && !P::home_v4(172, 15) && !P::home_v4(172, 32) && !P::home_v4(192, 169) && !P::home_v4(127, 0));
  // An address typed on the page (Setup > Second unit) when mDNS finds nothing: home-network IPv4 only.
  {
    unsigned v[4];
    CHECK(P::parse_v4("192.168.1.20", v) && v[0] == 192 && v[1] == 168 && v[2] == 1 && v[3] == 20);
    CHECK(P::parse_v4("10.0.0.1", v) && P::parse_v4("0.0.0.0", v));
    CHECK(!P::parse_v4("", v) && !P::parse_v4("192.168.1", v) && !P::parse_v4("192.168.1.2.3", v));
    CHECK(!P::parse_v4("192.168.1.256", v) && !P::parse_v4("192.168..1", v) && !P::parse_v4(".192.168.1.1", v));
    CHECK(!P::parse_v4("192.168.1.1.", v) && !P::parse_v4("192.168.1.1:6981", v) && !P::parse_v4(" 192.168.1.1", v));
    CHECK(!P::parse_v4("192.168.1.0001", v) && !P::parse_v4("smoker.local", v) && !P::parse_v4("1.2.3.4x", v));
    CHECK(P::typed_home_v4("192.168.1.20") && P::typed_home_v4("172.20.0.5") && P::typed_home_v4("10.1.2.3"));
    CHECK(!P::typed_home_v4("8.8.8.8") && !P::typed_home_v4("127.0.0.1") && !P::typed_home_v4("192.169.1.1"));
  }
  // X25519, RFC 7748 section 5.2 and 6.1
  {
    auto k = unhex("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
    auto u = unhex("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c");
    uint8_t out[32];
    P::x25519(out, k.data(), u.data());
    CHECK(std::memcmp(out, unhex("c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552").data(), 32) == 0);
    auto a = unhex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    auto b = unhex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    uint8_t pa[32], pb[32], sa[32], sb[32];
    P::x25519_base(pa, a.data());
    P::x25519_base(pb, b.data());
    CHECK(std::memcmp(pa, unhex("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a").data(), 32) == 0);
    CHECK(std::memcmp(pb, unhex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f").data(), 32) == 0);
    P::x25519(sa, a.data(), pb);
    P::x25519(sb, b.data(), pa);
    CHECK(std::memcmp(sa, unhex("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742").data(), 32) == 0);
    CHECK(std::memcmp(sa, sb, 32) == 0);
    // both units derive the same pairing key and code, whichever way round
    const P::Key ka = P::pairing_key(sa, 7, pa, 3, pb), kb = P::pairing_key(sb, 3, pb, 7, pa);
    CHECK(ka == kb);
    CHECK(P::pairing_code(ka) == P::pairing_code(kb) && P::pairing_code(ka) < 1000000);
    // the commitment is fixed by the key and differs for another key
    CHECK(P::pairing_commit(pa) == P::pairing_commit(pa) && !(P::pairing_commit(pa) == P::pairing_commit(pb)));
  }
  // ChaCha20, RFC 8439 section 2.4.2
  {
    std::vector<uint8_t> key(32);
    for (int i = 0; i < 32; i++)
      key[i] = uint8_t(i);
    auto nonce = unhex("000000000000004a00000000");
    std::string text = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, "
                       "sunscreen would be it.";
    std::vector<uint8_t> d(text.begin(), text.end());
    P::chacha20_xor(key.data(), nonce.data(), 1, d.data(), d.size());
    auto want = unhex("6e2e359a2568f98041ba0728dd0d6981e97e7aec1d4360c20a27afccfd9fae0bf91b65c5524733ab8f593dabcd62b357"
                      "1639d624e65152ab8f530c359f0861d807ca0dbf500d6a6156a38e088a22b65e52bc514d16ccf806818ce91ab7793736"
                      "5af90bbf74a35be6b40b8eedf2785e42874d");
    CHECK(d == want);
    P::chacha20_xor(key.data(), nonce.data(), 1, d.data(), d.size());
    CHECK(std::string(d.begin(), d.end()) == text);
  }
  // sealed frames: both directions, tamper, replay, wrong key
  {
    P::Key k{};
    k[0] = 1;
    P::Nonce na{}, nb{};
    na[0] = 0xAA;
    nb[0] = 0xBB;
    P::Channel a, b, c;
    a.start(k, 10, na, 20, nb);
    b.start(k, 20, nb, 10, na);
    std::string got;
    auto f1 = a.seal(std::string("pit 225"));
    CHECK(b.open(f1.data(), f1.size(), got) && got == "pit 225");
    CHECK(!b.open(f1.data(), f1.size(), got));  // replay
    auto f2 = b.seal(std::string("ok"));
    CHECK(a.open(f2.data(), f2.size(), got) && got == "ok");
    CHECK(!b.open(f2.data(), f2.size(), got));  // its own frame back: other direction's keys
    auto f3 = a.seal(std::string("food 1 203"));
    f3[12] ^= 1;
    CHECK(!b.open(f3.data(), f3.size(), got));  // tampered
    P::Key other = k;
    other[1] = 9;
    c.start(other, 20, nb, 10, na);
    auto f4 = a.seal(std::string("x"));
    CHECK(!c.open(f4.data(), f4.size(), got));  // not paired: can't read
    P::Channel d;
    d.start(k, 20, nb, 10, na);  // same key and nonces again (a new connection always has fresh nonces)
    auto f5 = a.seal(std::string("y"));
    CHECK(b.open(f5.data(), f5.size(), got) && got == "y");
    // another connection's nonces: frames from this one don't open there
    P::Nonce nc{};
    nc[0] = 0xCC;
    P::Channel e;
    e.start(k, 20, nc, 10, na);
    auto f6 = a.seal(std::string("z"));
    CHECK(!e.open(f6.data(), f6.size(), got));
  }
  // framing
  {
    P::FrameReader r;
    std::vector<uint8_t> body = {1, 2, 3}, out;
    auto w = P::frame(body);
    CHECK(r.feed(w.data(), 2) && !r.next(out));
    CHECK(r.feed(w.data() + 2, w.size() - 2) && r.next(out) && out == body && !r.next(out));
    const uint8_t huge[2] = {0xFF, 0xFF};
    CHECK(!r.feed(huge, 2));
  }
  // who holds the grill link
  {
    using P::LinkAction;
    P::LinkInputs in;
    CHECK(P::link_action(in) == LinkAction::CONNECT);  // alone
    in.peer_online = true;
    in.peer_has_link = true;
    CHECK(P::link_action(in) == LinkAction::HOLD_OFF);  // the peer has it
    in.peer_has_link = false;
    in.peer_prefers = true;  // the relay is up, nobody connected: its turn first
    CHECK(P::link_action(in) == LinkAction::HOLD_OFF);
    in.neither_ms = P::PEER_GRACE_MS;  // it couldn't: this unit tries
    CHECK(P::link_action(in) == LinkAction::CONNECT);
    in.i_have_link = true;  // box holds it, relay just came back
    in.peer_up_ms = 1000;
    CHECK(P::link_action(in) == LinkAction::CONNECT);
    in.peer_up_ms = P::HANDBACK_AFTER_MS;
    CHECK(P::link_action(in) == LinkAction::RELEASE);  // hand back
    in.cook_busy = true;
    CHECK(P::link_action(in) == LinkAction::CONNECT);  // not in the middle of a change
    in.cook_busy = false;
    in.released_ms = 5 * 60000;
    CHECK(P::link_action(in) == LinkAction::CONNECT);  // a hand-back just failed: keep it a while
    in.i_have_link = false;
    in.released_ms = 1000;
    in.neither_ms = P::PEER_GRACE_MS;
    CHECK(P::link_action(in) == LinkAction::HOLD_OFF);  // just let go: the relay's window
    // both connected somehow: the preferred one keeps it
    P::LinkInputs both;
    both.peer_online = both.i_have_link = both.peer_has_link = true;
    both.i_prefer = true;
    CHECK(P::link_action(both) == LinkAction::CONNECT);
    both.i_prefer = false;
    both.peer_prefers = true;
    CHECK(P::link_action(both) == LinkAction::RELEASE);
    both.peer_prefers = false;
    both.i_win_tie = true;
    CHECK(P::link_action(both) == LinkAction::CONNECT);
    // A companion never takes the grill: alone, with the controller down, or with neither connected.
    P::LinkInputs comp;
    comp.i_companion = true;
    CHECK(P::link_action(comp) == LinkAction::HOLD_OFF);
    comp.peer_online = true;
    comp.neither_ms = 10 * P::PEER_GRACE_MS;
    comp.i_win_tie = comp.i_prefer = true;
    CHECK(P::link_action(comp) == LinkAction::HOLD_OFF);
    comp.peer_has_link = true;
    CHECK(P::link_action(comp) == LinkAction::HOLD_OFF);
  }
  {
    // Which record wins when the two units meet again.
    P::RecordInputs in;
    in.remote_epoch = 100;
    in.local_epoch = 200;
    CHECK(P::take_record(in));  // a change sent live always counts
    in.snapshot = true;
    in.known_here = true;
    CHECK(!P::take_record(in));  // this unit's change is newer
    in.remote_epoch = 300;
    CHECK(P::take_record(in));  // the other's is newer
    in.remote_epoch = in.local_epoch = 0;  // no clock, or just paired (this unit joined the other)
    CHECK(!P::take_record(in));
    in.this_follows = true;
    CHECK(P::take_record(in));  // a tie goes to the unit in charge
    P::RecordInputs cook;
    cook.snapshot = cook.journal = true;
    CHECK(P::take_record(cook));  // a cook only the other unit has
    cook.remote_empty = true;
    CHECK(!P::take_record(cook));  // ...but not a deletion of one this unit never had
    cook.remote_empty = false;
    cook.known_here = true;
    cook.local_epoch = 500;  // deleted here after the other last changed it
    cook.remote_epoch = 400;
    CHECK(!P::take_record(cook));  // stays deleted
  }
  printf("peer link ok\n");
}
static const bool peer_ran = (test_peer(), true);
