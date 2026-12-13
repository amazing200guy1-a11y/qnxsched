#include "qnx_sched.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef __QNXNTO__
#include <pthread.h>
#include <sched.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#endif

namespace qnxsched {

namespace {

inline uint64_t gcd_u64(uint64_t a, uint64_t b) noexcept {
    while (b != 0ULL) {
        const uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a == 0ULL ? 1ULL : a;
}

inline uint64_t lcm_u64(uint64_t a, uint64_t b) noexcept {
    if (a == 0ULL || b == 0ULL) return 0ULL;
    return (a / gcd_u64(a, b)) * b;
}

inline uint64_t ceil_div(uint64_t num, uint64_t den) noexcept {
    if (den == 0ULL) return num;
    return (num + den - 1ULL) / den;
}

}  // namespace

namespace qnx_hal {

uint64_t sample_clock_cycles() noexcept {
#ifdef __QNXNTO__
    return ClockCycles();
#else
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
#endif
}

uint64_t cycles_per_second() noexcept {
#ifdef __QNXNTO__
    const uint64_t cps = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    return cps > 0ULL ? cps : 1000000000ULL;
#else
    return 1000000000ULL;
#endif
}

uint64_t cycles_to_ns(uint64_t delta_cycles, uint64_t cps) noexcept {
    if (cps == 0ULL) return 0ULL;
#if defined(__SIZEOF_INT128__)
    const __int128 scaled = static_cast<__int128>(delta_cycles) * static_cast<__int128>(1000000000ULL);
    return static_cast<uint64_t>(scaled / static_cast<__int128>(cps));
#else
    return (delta_cycles * 1000000000ULL) / cps;
#endif
}

int32_t current_qnx_priority() noexcept {
#ifdef __QNXNTO__
    struct sched_param sp {};
    int policy = 0;
    if (pthread_getschedparam(pthread_self(), &policy, &sp) == 0) {
        return sp.sched_priority;
    }
    return -1;
#else
    return 20;  // Deterministic host default priority parity
#endif
}

}  // namespace qnx_hal

void SchedulabilityAnalyzer::reset() noexcept {
    count_ = 0U;
    tasks_.fill(RtTask{});
}

bool SchedulabilityAnalyzer::add_task(const RtTask& task) noexcept {
    if (count_ >= kMaxTasks || task.period_us == 0ULL || task.wcet_us == 0ULL) {
        return false;
    }
    RtTask copy = task;
    if (copy.deadline_us == 0ULL || copy.deadline_us > copy.period_us) {
        copy.deadline_us = copy.period_us;
    }
    tasks_[count_++] = copy;
    return true;
}

uint64_t SchedulabilityAnalyzer::compute_blocking_us(std::size_t idx, SyncProtocol sync) const noexcept {
    const RtTask& target = tasks_[idx];
    uint64_t blocking = 0ULL;

    for (std::size_t j = 0U; j < count_; ++j) {
        if (j == idx) continue;
        const RtTask& other = tasks_[j];

        // Unbounded priority inversion: medium-priority tasks preempt lower-priority lock holder
        if (sync == SyncProtocol::NONE_UNBOUNDED) {
            const bool shares_mutex = (target.wait_mutex >= 0 && other.hold_mutex == target.wait_mutex) ||
                                      (target.hold_mutex >= 0 && other.hold_mutex == target.hold_mutex);
            if (shares_mutex && other.priority < target.priority) {
                blocking += other.cs_len_us;
                // Add transitive medium-priority interference under unbounded inversion
                for (std::size_t m = 0U; m < count_; ++m) {
                    if (tasks_[m].priority > other.priority && tasks_[m].priority < target.priority) {
                        blocking += tasks_[m].wcet_us;
                    }
                }
            }
        } else if (sync == SyncProtocol::PRIORITY_INHERITANCE) {
            if (target.wait_mutex >= 0 && other.hold_mutex == target.wait_mutex && other.priority < target.priority) {
                blocking = std::max(blocking, other.cs_len_us);
            }
        } else {
            // Immediate Priority Ceiling Protocol: at most 1 single lower-priority critical section
            if (other.priority < target.priority && other.cs_len_us > 0ULL && target.hold_mutex >= 0) {
                blocking = std::max(blocking, other.cs_len_us);
            }
        }
    }
    return blocking;
}

bool SchedulabilityAnalyzer::detect_deadlock_cycle() const noexcept {
    // Wait-for graph over tasks via mutexes: task i waits on hold_mutex of task j
    std::array<int8_t, kMaxTasks> color{};  // 0=unvisited, 1=visiting, 2=done

    for (std::size_t start = 0U; start < count_; ++start) {
        if (color[start] == 2) continue;

        std::array<std::size_t, kMaxTasks> stack{};
        std::size_t sp = 0U;
        stack[sp++] = start;

        std::size_t steps = 0U;
        std::size_t cur = start;
        while (steps < count_ + 2U) {
            color[cur] = 1;
            const int8_t need = tasks_[cur].wait_mutex;
            if (need < 0) break;

            int16_t holder = -1;
            for (std::size_t j = 0U; j < count_; ++j) {
                if (j != cur && tasks_[j].hold_mutex == need) {
                    holder = static_cast<int16_t>(j);
                    break;
                }
            }
            if (holder < 0) break;

            const std::size_t next = static_cast<std::size_t>(holder);
            if (color[next] == 1) {
                return true;  // Cycle confirmed in Wait-For Resource Graph!
            }
            if (color[next] == 2) break;
            cur = next;
            if (sp < kMaxTasks) stack[sp++] = cur;
            ++steps;
        }
        for (std::size_t k = 0U; k < sp; ++k) {
            color[stack[k]] = 2;
        }
    }
    return false;
}

SchedulabilityReport SchedulabilityAnalyzer::analyze(SyncProtocol sync) const noexcept {
    SchedulabilityReport rep{};
    rep.task_count = count_;
    if (count_ == 0U) return rep;

    double util_sum = 0.0;
    double hyp_prod = 1.0;
    uint64_t hyper = 1ULL;

    for (std::size_t i = 0U; i < count_; ++i) {
        const double ui = static_cast<double>(tasks_[i].wcet_us) / static_cast<double>(tasks_[i].period_us);
        util_sum += ui;
        hyp_prod *= (ui + 1.0);
        hyper = lcm_u64(hyper, tasks_[i].period_us);
    }

    const double n_d = static_cast<double>(count_);
    rep.total_utilization = util_sum;
    rep.liu_layland_bound = n_d * (std::pow(2.0, 1.0 / n_d) - 1.0);
    rep.hyperbolic_product = hyp_prod;
    rep.liu_layland_pass = (util_sum <= rep.liu_layland_bound + 1e-9);
    rep.hyperbolic_pass = (hyp_prod <= 2.0 + 1e-9);
    rep.hyperperiod_us = hyper;
    rep.deadlock_cycle_detected = detect_deadlock_cycle();

    bool all_rta_ok = !rep.deadlock_cycle_detected;
    bool any_inversion = false;

    for (std::size_t i = 0U; i < count_; ++i) {
        const RtTask& ti = tasks_[i];
        const uint64_t blocking = compute_blocking_us(i, sync);
        if (sync == SyncProtocol::NONE_UNBOUNDED && blocking > ti.cs_len_us) {
            any_inversion = true;
        }

        uint64_t r_prev = ti.wcet_us + blocking;
        uint32_t iters = 0U;
        bool converged = false;

        while (iters < kMaxRtaIterations) {
            ++iters;
            uint64_t interference = 0ULL;
            for (std::size_t j = 0U; j < count_; ++j) {
                if (j == i) continue;
                if (tasks_[j].priority > ti.priority) {
                    interference += ceil_div(r_prev, tasks_[j].period_us) * tasks_[j].wcet_us;
                }
            }
            const uint64_t r_next = ti.wcet_us + blocking + interference;
            if (r_next == r_prev) {
                converged = true;
                break;
            }
            r_prev = r_next;
            if (r_prev > ti.deadline_us) {
                break;
            }
        }

        const bool ok = converged && (r_prev <= ti.deadline_us) && !rep.deadlock_cycle_detected;
        if (!ok) all_rta_ok = false;

        rep.task_results[i] = RtaTaskResult{
            ti.id,
            r_prev,
            blocking,
            ti.deadline_us,
            iters,
            ok,
            converged
        };
    }

    rep.exact_rta_pass = all_rta_ok;
    rep.priority_inversion_risk = any_inversion;
    return rep;
}

std::size_t SchedulabilityAnalyzer::simulate_gantt(
    std::array<GanttSample, kMaxGanttTicks>& out_timeline,
    uint64_t step_us,
    std::size_t num_steps) const noexcept {
    if (count_ == 0U || step_us == 0ULL) return 0U;
    const std::size_t steps = std::min(num_steps, kMaxGanttTicks);

    std::array<uint64_t, kMaxTasks> rem{};
    std::array<uint64_t, kMaxTasks> abs_deadline{};
    for (std::size_t i = 0U; i < count_; ++i) {
        rem[i] = tasks_[i].wcet_us;
        abs_deadline[i] = tasks_[i].deadline_us;
    }

    for (std::size_t s = 0U; s < steps; ++s) {
        const uint64_t now_us = static_cast<uint64_t>(s) * step_us;
        bool missed = false;

        if (s > 0U) {
            for (std::size_t i = 0U; i < count_; ++i) {
                if (now_us > abs_deadline[i] && rem[i] > 0ULL) {
                    missed = true;
                }
                if (now_us % tasks_[i].period_us == 0ULL) {
                    if (rem[i] > 0ULL) missed = true;
                    rem[i] = tasks_[i].wcet_us;
                    abs_deadline[i] = now_us + tasks_[i].deadline_us;
                }
            }
        }

        int16_t best_idx = -1;
        uint32_t best_prio = 0U;
        for (std::size_t i = 0U; i < count_; ++i) {
            if (rem[i] > 0ULL && (best_idx < 0 || tasks_[i].priority > best_prio)) {
                best_idx = static_cast<int16_t>(i);
                best_prio = tasks_[i].priority;
            }
        }

        if (best_idx >= 0) {
            const std::size_t bi = static_cast<std::size_t>(best_idx);
            const uint64_t consume = std::min(rem[bi], step_us);
            rem[bi] -= consume;
            out_timeline[s] = GanttSample{now_us, static_cast<int16_t>(tasks_[bi].id), missed};
        } else {
            out_timeline[s] = GanttSample{now_us, -1, missed};
        }
    }
    return steps;
}

JitterStats SchedulabilityAnalyzer::measure_jitter_from_cycles(
    const uint64_t* deltas_cycles,
    std::size_t count,
    uint64_t expected_period_ns,
    uint64_t cps) noexcept {
    JitterStats js{};
    if (deltas_cycles == nullptr || count == 0U || cps == 0ULL) return js;

    uint64_t min_v = UINT64_MAX;
    uint64_t max_v = 0ULL;
    double sum = 0.0;
    double max_j = 0.0;

    for (std::size_t i = 0U; i < count; ++i) {
        const uint64_t ns = qnx_hal::cycles_to_ns(deltas_cycles[i], cps);
        if (ns < min_v) min_v = ns;
        if (ns > max_v) max_v = ns;
        sum += static_cast<double>(ns);
        const double j = std::fabs(static_cast<double>(ns) - static_cast<double>(expected_period_ns));
        if (j > max_j) max_j = j;
    }

    js.samples = count;
    js.min_ns = min_v;
    js.max_ns = max_v;
    js.mean_ns = sum / static_cast<double>(count);
    js.max_jitter_ns = max_j;
    return js;
}

}  // namespace qnxsched

#ifndef QNXSCHED_NO_MAIN
int main(int argc, char** argv) {
    using namespace qnxsched;

    SchedulabilityAnalyzer analyzer{};
    RtTask t1{};
    t1.id = 1;
    std::snprintf(t1.name, sizeof(t1.name), "ABS_BRAKE_LOOP");
    t1.priority = 60;
    t1.wcet_us = 1200;
    t1.period_us = 5000;
    t1.deadline_us = 5000;

    RtTask t2{};
    t2.id = 2;
    std::snprintf(t2.name, sizeof(t2.name), "EPS_STEER_CTRL");
    t2.priority = 45;
    t2.wcet_us = 2500;
    t2.period_us = 10000;
    t2.deadline_us = 10000;

    RtTask t3{};
    t3.id = 3;
    std::snprintf(t3.name, sizeof(t3.name), "RADAR_FUSION");
    t3.priority = 30;
    t3.wcet_us = 4000;
    t3.period_us = 20000;
    t3.deadline_us = 20000;

    analyzer.add_task(t1);
    analyzer.add_task(t2);
    analyzer.add_task(t3);

    const SchedulabilityReport r = analyzer.analyze(SyncProtocol::PRIORITY_INHERITANCE);
    const bool json_mode = (argc > 1 && std::strcmp(argv[1], "--json") == 0);

    if (json_mode) {
        std::printf(
            "{\"qnx_priority\":%d,\"utilization\":%.4f,\"liu_layland_bound\":%.4f,\"hyperbolic_product\":%.4f,"
            "\"exact_rta_pass\":%s,\"deadlock\":%s,\"hyperperiod_us\":%llu}\n",
            qnx_hal::current_qnx_priority(),
            r.total_utilization,
            r.liu_layland_bound,
            r.hyperbolic_product,
            r.exact_rta_pass ? "true" : "false",
            r.deadlock_cycle_detected ? "true" : "false",
            static_cast<unsigned long long>(r.hyperperiod_us));
    } else {
        std::printf(
            "QNXSched Real-Time Analyzer | U=%.2f%% (LL=%.2f%%, Hyp=%.4f) | Exact RTA=%s | Deadlock=%s | H=%llu us\n",
            r.total_utilization * 100.0,
            r.liu_layland_bound * 100.0,
            r.hyperbolic_product,
            r.exact_rta_pass ? "PASS" : "FAIL",
            r.deadlock_cycle_detected ? "YES" : "NO",
            static_cast<unsigned long long>(r.hyperperiod_us));
    }
    return r.exact_rta_pass ? 0 : 2;
}
#endif
