#ifndef QNXSCHED_QNX_SCHED_HPP
#define QNXSCHED_QNX_SCHED_HPP

#include <array>
#include <cstddef>
#include <cstdint>

namespace qnxsched {

static constexpr std::size_t kMaxTasks = 12U;
static constexpr std::size_t kMaxMutexes = 8U;
static constexpr std::size_t kMaxGanttTicks = 240U;
static constexpr uint32_t kMaxRtaIterations = 256U;

enum class SyncProtocol : uint8_t {
    NONE_UNBOUNDED = 0,          // Causes Mars Pathfinder-style priority inversion
    PRIORITY_INHERITANCE = 1,    // POSIX / QNX PTHREAD_PRIO_INHERIT
    PRIORITY_CEILING = 2         // Immediate Priority Ceiling Protocol (IPCP)
};

struct RtTask {
    uint16_t id{0};
    char name[24]{};
    uint32_t priority{10};       // Higher number = higher QNX Neutrino priority (1..255)
    uint64_t wcet_us{0};         // C_i: Worst-Case Execution Time (microseconds)
    uint64_t period_us{0};       // T_i: Task period (microseconds)
    uint64_t deadline_us{0};     // D_i: Relative deadline <= T_i (0 defaults to T_i)
    uint64_t cs_len_us{0};       // Longest mutex critical section duration
    int8_t hold_mutex{-1};       // Mutex currently held (-1 = none)
    int8_t wait_mutex{-1};       // Mutex waiting on (-1 = none)
};

struct RtaTaskResult {
    uint16_t id{0};
    uint64_t response_time_us{0};   // R_i converged fixed-point response time
    uint64_t blocking_us{0};        // B_i blocking bound from lower-prio mutex holders
    uint64_t deadline_us{0};
    uint32_t iterations{0};
    bool schedulable{true};
    bool converged{true};
};

struct SchedulabilityReport {
    double total_utilization{0.0};
    double liu_layland_bound{1.0};
    double hyperbolic_product{1.0};
    bool liu_layland_pass{true};
    bool hyperbolic_pass{true};
    bool exact_rta_pass{true};
    bool priority_inversion_risk{false};
    bool deadlock_cycle_detected{false};
    std::array<RtaTaskResult, kMaxTasks> task_results{};
    std::size_t task_count{0};
    uint64_t hyperperiod_us{0};
};

struct JitterStats {
    uint64_t samples{0};
    uint64_t min_ns{0};
    uint64_t max_ns{0};
    double mean_ns{0.0};
    double max_jitter_ns{0.0};
};

struct GanttSample {
    uint64_t tick_us{0};
    int16_t running_task_id{-1};  // -1 = idle
    bool deadline_missed{false};
};

namespace qnx_hal {
uint64_t sample_clock_cycles() noexcept;
uint64_t cycles_per_second() noexcept;
uint64_t cycles_to_ns(uint64_t delta_cycles, uint64_t cps) noexcept;
int32_t current_qnx_priority() noexcept;
}  // namespace qnx_hal

class SchedulabilityAnalyzer {
public:
    SchedulabilityAnalyzer() noexcept = default;

    void reset() noexcept;
    bool add_task(const RtTask& task) noexcept;

    SchedulabilityReport analyze(SyncProtocol sync = SyncProtocol::PRIORITY_INHERITANCE) const noexcept;

    std::size_t simulate_gantt(
        std::array<GanttSample, kMaxGanttTicks>& out_timeline,
        uint64_t step_us,
        std::size_t num_steps) const noexcept;

    static JitterStats measure_jitter_from_cycles(
        const uint64_t* deltas_cycles,
        std::size_t count,
        uint64_t expected_period_ns,
        uint64_t cps) noexcept;

private:
    uint64_t compute_blocking_us(std::size_t idx, SyncProtocol sync) const noexcept;
    bool detect_deadlock_cycle() const noexcept;

    std::array<RtTask, kMaxTasks> tasks_{};
    std::size_t count_{0};
};

}  // namespace qnxsched

#endif  // QNXSCHED_QNX_SCHED_HPP
