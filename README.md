# QNXSched Studio — Formal Response-Time, Priority-Inversion & Deadlock Verifier for QNX 8.0

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![CI: C++17 Verification](https://github.com/amazing200guy1-a11y/qnxsched/actions/workflows/ci.yml/badge.svg)](https://github.com/amazing200guy1-a11y/qnxsched/actions/workflows/ci.yml)
[![C++17 Tests: 8/8 Pass](https://img.shields.io/badge/C%2B%2B17%20Tests-8%2F8%20Pass-brightgreen)](test/qnx_sched_test.cpp)
[![Live Studio: 4 Screens](https://img.shields.io/badge/Live%20Studio-Titanium%204--Tab-00A3E0)](https://amazing200guy1-a11y.github.io/qnxsched/)
[![Best Codelab: QNX 8.0](https://img.shields.io/badge/Codelab-QNX%208.0%20Guide-blue)](CODELAB.md)

**Prove your QNX 8.0 real-time threads will NEVER miss a deadline, starve behind a mutex, or deadlock — on your host machine before flashing target hardware.**

Engineered for the **BlackBerry QNX Global Hackathon 2026** (*Developer Tooling & Host Tools* + *Best Codelab/Tutorial* + *Best Use of QNX-specific Technologies*).

- **Video Demo (YouTube):** https://youtu.be/5o4fcBTkpa4?si=ITYUrK3UGGQ0xygL
- **Live 4-Screen Titanium Studio:** https://amazing200guy1-a11y.github.io/qnxsched/
- **Step-by-Step Codelab:** [CODELAB.md](CODELAB.md)
- **Titanium 3D Motion Intro:** [intro.html](https://amazing200guy1-a11y.github.io/qnxsched/intro.html)
- **GitHub Source:** https://github.com/amazing200guy1-a11y/qnxsched

---

## The Problem in 10 Seconds

1. **Simple CPU averages hide fatal crashes:** Think of a **fire truck** (your high-priority braking or flight-control loop) stuck behind a slow **delivery van** (a low-priority logging thread holding a shared mutex) while medium cars keep cutting in front. Even when CPU load reads **45%**, the fire truck misses its deadline (**Mars Pathfinder Priority Inversion**).
2. **Textbook bounds fail real engineers both ways:** Classic Liu-Layland limits reject valid **91.7%** harmonic schedules, while hidden circular mutex locks silently hang RTOS targets in the field.
3. **QNXSched catches every failure before hardware deployment:** Exact fixed-point Response-Time Analysis (RTA), hyperbolic utilization bounds, DFS mutex deadlock detection, discrete hyperperiod Gantt simulation, and `ClockCycles()` nanosecond jitter telemetry compiled cleanly in zero-heap C++17 (`qcc -Vgcc_ntox86_64` & `g++ -std=c++17 -O3`).

---

## 5 Hidden Real-Time Timing Traps (And How QNXSched Solves Every One)

| # | Real-Time Timing Trap | Why Simple Profilers Miss It | How QNXSched Solves It |
| :--- | :--- | :--- | :--- |
| **1** | **Unbounded Priority Inversion (`U = 45%` Miss)** | Average CPU stays well below `70%`, hiding medium-priority preemption of low-priority lock holders. | **Transitive Blocking Model:** Computes exact `B_i = 5,400 us` miss under `NONE_UNBOUNDED` vs `400 us` under QNX `PTHREAD_PRIO_INHERIT`. |
| **2** | **Pessimistic Liu-Layland Rejection (`U = 91.7%`)** | Classic `n(2^(1/n)-1) = 77.98%` limit forces engineers to over-provision hardware needlessly. | **Exact Fixed-Point RTA + Hyperbolic Bound:** Proves `R3 = 11,000 us <= 12,000 us` converges with zero misses. |
| **3** | **Circular Mutex Wait Deadlocks (`M0 <-> M1`)** | Utilization formulas ignore resource lock topology completely. | **Zero-Heap DFS Wait-For Graph:** Scans `hold_mutex` and `wait_mutex` edges in $O(V)$ stack memory and fails closed before scheduling. |
| **4** | **64-Bit Cycle Overflow on `ClockCycles()`** | Multiplying large hardware cycle deltas by `10^9` overflows `uint64_t` over multi-day uptimes. | **Widened `__int128` Nanosecond Scaling:** Converts `ClockCycles()` / `SYSPAGE_ENTRY(qtime)->cycles_per_sec` cleanly without overflow. |
| **5** | **Heap Fragmentation Inside Diagnostic Hooks** | Dynamic `std::vector` / `malloc` inside RTOS tooling adds non-deterministic allocation jitter. | **100% Stack-Allocated `noexcept` Engine:** Fixed `std::array` bounds (`kMaxTasks`, `kMaxGanttTicks`) ensure deterministic `O(1)` memory. |

---

## Architecture Diagram

```mermaid
flowchart TD
    A["QNX Task Set (WCET C_i, Period T_i, Prio, Mutex Hold/Wait)"] --> B["1. Zero-Heap DFS Wait-For Graph (hold_mutex <-> wait_mutex)"]
    B -->|"Cycle Found"| X["FAIL-CLOSED: DEADLOCK_CYCLE_DETECTED"]
    B -->|"Acyclic"| C["2. Sync Blocking Bound B_i (NONE_UNBOUNDED vs PRIO_INHERIT vs IPCP)"]
    C --> D["3. Fixed-Point RTA Loop: R_i(k+1) = C_i + B_i + Sum ceil(R_i/T_j)*C_j"]
    D -->|"R_i > D_i"| Y["FAIL: EXACT_RTA_DEADLINE_MISS (Trace Exported)"]
    D -->|"R_i <= D_i"| E["4. Hyperperiod Gantt Sim (LCM) + __int128 ClockCycles() Jitter Telemetry"]
    E --> F["VERIFIED SCHEDULABLE -> CLI --json + 4-Tab Titanium Studio"]
```

---

## Complete Mathematical Formulations

Every invariant executes deterministically inside [`src/qnx_sched.cpp`](src/qnx_sched.cpp):

1. **Liu-Layland & Hyperbolic Utilization Bounds:**
   $$U = \sum_{i=1}^n \frac{C_i}{T_i} \le n\left(2^{1/n} - 1\right), \qquad \prod_{i=1}^n \left(\frac{C_i}{T_i} + 1\right) \le 2$$

2. **Exact Fixed-Point Iterative Response-Time Analysis (RTA):**
   $$R_i^{(k+1)} = C_i + B_i + \sum_{j \in hp(i)} \left\lceil \frac{R_i^{(k)}}{T_j} \right\rceil C_j$$
   Iterates up to convergence ($R_i^{(k+1)} = R_i^{(k)}$) or immediate exit upon $R_i > D_i$.

3. **Hyperperiod & QNX Hardware Jitter Conversion (`__int128`):**
   $$H = \operatorname{lcm}(T_1, T_2, \dots, T_n), \qquad \Delta t_{\text{ns}} = \frac{\Delta C \cdot 10^9}{\text{SYSPAGE\_ENTRY}(qtime)\to\text{cycles\_per\_sec}}$$

---

## Try It in Two Minutes

| Step | Action | What You Observe |
| :---: | :--- | :--- |
| **1** | Run `make test` *(Windows: `mingw32-make test`)* | Compiles cleanly with `g++ -std=c++17 -O3 -Wall -Wextra -Werror` and passes **8/8 C++17 invariants**. |
| **2** | Run `make host && ./build/qnx_sched --json` | Prints live JSON telemetry (`utilization: 0.6900`, `liu_layland_bound: 0.7798`, `exact_rta_pass: true`, `hyperperiod_us: 20000`). |
| **3** | Open [Live 4-Screen Studio](https://amazing200guy1-a11y.github.io/qnxsched/) | Explore Tabs 1–4: toggle **Preset B (`91.7%`)**, **Priority Inversion (`PRIO_INHERIT`)**, **Circular Deadlock**, and **Hyperperiod Gantt**. |

---

## Verified Today (`8/8` Local + Ubuntu Linux CI) vs. Current Boundary

| Verified Live & On CI (`8/8` C++17 Pass) | Current Boundary |
| :--- | :--- |
| Compiled warning-free on Windows MinGW `g++ 16.2.0` & Ubuntu Linux GitHub Actions CI (`-std=c++17 -O3 -Wall -Wextra -Werror`), passing **8/8** RTA, priority-inversion, deadlock, Gantt, and jitter invariants | Native QNX SDP 8.0 build target (`make qnx` -> `qcc -Vgcc_ntox86_64`) targets `#ifdef __QNXNTO__` (`<sys/neutrino.h>`, `ClockCycles()`, `cycles_per_sec`) and awaits execution inside a QNX 8.0 target / QEMU VM |
| Live 4-screen Titanium web studio deployed & verified HTTP 200 on GitHub Pages alongside `CODELAB.md` | Browser cockpit visualizes pre-computed + interactive scheduling presets rather than ingesting live `.kev` kernel trace binaries yet |

---

## Build & Run Commands

```bash
# 1. Host Verification Suite & JSON Telemetry (g++ -std=c++17 -O3)
make test
make host && ./build/qnx_sched --json

# 2. Native QNX Neutrino 8.0 Cross-Compile (requires QNX SDP 8.0 environment)
source ~/qnx800/qnxsdp-env.sh
make qnx
# Or ARM64 / Raspberry Pi 5 target:
make qnx QNX_ARCH=gcc_ntoaarch64le
```

---

## License
MIT License — Copyright (c) 2026 Usman Bamidele.
