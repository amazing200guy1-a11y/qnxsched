#include "../src/qnx_sched.hpp"

#include <array>
#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void check(bool cond, const char* name) {
    if (cond) {
        std::printf("  [PASS] %s\n", name);
    } else {
        std::printf("  [FAIL] %s\n", name);
        ++g_failures;
    }
}

using namespace qnxsched;

void test_liu_layland_vs_hyperbolic_and_exact_rta() {
    SchedulabilityAnalyzer a{};
    // U = 0.4 + 0.4 = 0.80 -> Liu-Layland 2-task bound = 0.8284 -> both pass
    RtTask t1{1, "T1_SENSOR", 50, 2000, 5000, 5000, 0, -1, -1};
    RtTask t2{2, "T2_ACTUATOR", 30, 4000, 10000, 10000, 0, -1, -1};
    a.add_task(t1);
    a.add_task(t2);
    const SchedulabilityReport r1 = a.analyze();
    check(r1.liu_layland_pass && r1.hyperbolic_pass && r1.exact_rta_pass &&
          r1.task_results[0].response_time_us == 2000ULL &&
          r1.task_results[1].response_time_us == 8000ULL,
          "RTA: Exact fixed-point response time R1=2000us, R2=8000us (<10000us)");

    // Classic task set exceeding Liu-Layland (~77.98% for n=3) yet schedulable by Hyperbolic & Exact RTA!
    // T1: 1/4=0.25, T2: 2/6=0.3333, T3: 3/12=0.25 => U = 0.8333 > 0.7798, Hyp = 1.25*1.3333*1.25 = 2.083
    // Better hyperbolic-exact harmonic set: T1=1/3 (0.333), T2=2/6 (0.333), T3=3/12 (0.25) => U=0.9167 > LL, yet EXACT RTA fits!
    a.reset();
    RtTask h1{1, "H1", 60, 1000, 3000, 3000, 0, -1, -1};
    RtTask h2{2, "H2", 40, 2000, 6000, 6000, 0, -1, -1};
    RtTask h3{3, "H3", 20, 3000, 12000, 12000, 0, -1, -1};
    a.add_task(h1);
    a.add_task(h2);
    a.add_task(h3);
    const SchedulabilityReport r_harm = a.analyze();
    check(!r_harm.liu_layland_pass && r_harm.exact_rta_pass && r_harm.task_results[2].response_time_us == 11000ULL,
          "RTA: Proves exact fixed-point RTA passes U=91.7% harmonic set where naive Liu-Layland rejects");
}

void test_overload_deadline_miss() {
    SchedulabilityAnalyzer a{};
    RtTask t1{1, "OVER1", 50, 3000, 5000, 5000, 0, -1, -1};
    RtTask t2{2, "OVER2", 30, 5000, 10000, 10000, 0, -1, -1};  // U = 0.6 + 0.5 = 1.10 > 1.0
    a.add_task(t1);
    a.add_task(t2);
    const SchedulabilityReport r = a.analyze();
    check(!r.exact_rta_pass && !r.task_results[1].schedulable && r.task_results[1].response_time_us > 10000ULL,
          "RTA: Catches processor overload deadline miss (U=110%, R2 > D2)");
}

void test_priority_inversion_vs_inheritance() {
    SchedulabilityAnalyzer a{};
    // High prio (60) waits on mutex 0 held by Low prio (10); Medium prio (40) causes unbounded inversion!
    RtTask high{1, "HIGH_CTRL", 60, 1000, 5000, 5000, 200, -1, 0};
    RtTask med{2, "MED_LOG", 40, 5000, 20000, 20000, 0, -1, -1};
    RtTask low{3, "LOW_BUS", 10, 2000, 40000, 40000, 400, 0, -1};
    a.add_task(high);
    a.add_task(med);
    a.add_task(low);

    const SchedulabilityReport r_bad = a.analyze(SyncProtocol::NONE_UNBOUNDED);
    const SchedulabilityReport r_good = a.analyze(SyncProtocol::PRIORITY_INHERITANCE);

    check(!r_bad.exact_rta_pass && r_bad.priority_inversion_risk && r_bad.task_results[0].blocking_us >= 5400ULL,
          "Sync: Unbounded priority inversion triggers deadline miss (B_high = 5400us > D=5000us)");
    check(r_good.exact_rta_pass && !r_good.priority_inversion_risk && r_good.task_results[0].blocking_us == 400ULL,
          "Sync: PTHREAD_PRIO_INHERIT caps blocking to B=400us and restores deadline schedulability");
}

void test_deadlock_cycle_detection() {
    SchedulabilityAnalyzer a{};
    // T1 holds Mutex 0 waits Mutex 1; T2 holds Mutex 1 waits Mutex 0 -> cycle!
    RtTask t1{1, "T1_A", 50, 1000, 10000, 10000, 100, 0, 1};
    RtTask t2{2, "T2_B", 30, 1000, 10000, 10000, 100, 1, 0};
    a.add_task(t1);
    a.add_task(t2);
    const SchedulabilityReport r = a.analyze();
    check(r.deadlock_cycle_detected && !r.exact_rta_pass,
          "Deadlock: Wait-For graph detects circular mutex lock (M0 <-> M1) and fails closed");
}

void test_gantt_simulation_and_clockcycles_jitter() {
    SchedulabilityAnalyzer a{};
    RtTask t1{1, "T1", 50, 1000, 4000, 4000, 0, -1, -1};
    RtTask t2{2, "T2", 30, 2000, 8000, 8000, 0, -1, -1};
    a.add_task(t1);
    a.add_task(t2);

    std::array<GanttSample, kMaxGanttTicks> gantt{};
    const std::size_t n = a.simulate_gantt(gantt, 1000ULL, 8U);
    bool no_miss = (n == 8U);
    for (std::size_t i = 0U; i < n; ++i) {
        if (gantt[i].deadline_missed) no_miss = false;
    }
    // Tick 0: T1, Tick 1000..2999: T2, Tick 4000: T1 preempts/runs
    check(no_miss && gantt[0].running_task_id == 1 && gantt[1].running_task_id == 2 && gantt[4].running_task_id == 1,
          "Gantt: Discrete hyperperiod simulation verifies RM execution order with zero deadline misses");

    const uint64_t deltas[4] = {1000000ULL, 1002500ULL, 998000ULL, 1001000ULL};  // @ 1GHz
    const JitterStats js = SchedulabilityAnalyzer::measure_jitter_from_cycles(deltas, 4U, 1000000ULL, 1000000000ULL);
    check(js.samples == 4U && js.min_ns == 998000ULL && js.max_ns == 1002500ULL && std::fabs(js.max_jitter_ns - 2500.0) < 1.0,
          "Jitter: ClockCycles() analyzer measures exact min/max/max_jitter = 2500 ns");
}

}  // namespace

int main() {
    std::printf("QNXSCHED C++17 SCHEDULABILITY KERNEL TEST SUITE\n");
    test_liu_layland_vs_hyperbolic_and_exact_rta();
    test_overload_deadline_miss();
    test_priority_inversion_vs_inheritance();
    test_deadlock_cycle_detection();
    test_gantt_simulation_and_clockcycles_jitter();

    if (g_failures == 0) {
        std::printf("\nALL C++17 QNXSCHED INVARIANTS PASSED (0 FAILURES).\n");
        return 0;
    }
    return 1;
}
