# QNXSched — Real-Time Schedulability, Response-Time & Priority-Inversion Host Tool for QNX 8.0

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![CI: C++17 Verification](https://github.com/amazing200guy1-a11y/qnxsched/actions/workflows/ci.yml/badge.svg)](https://github.com/amazing200guy1-a11y/qnxsched/actions/workflows/ci.yml)
[![C++17 Tests: 8/8 Pass](https://img.shields.io/badge/C%2B%2B17%20Tests-8%2F8%20Pass-brightgreen)](test/qnx_sched_test.cpp)

**Prove your QNX 8.0 real-time threads will NEVER miss a deadline or deadlock — on your host machine before flashing hardware.**

Built for **BlackBerry QNX Global Hackathon 2026** (*Developer Tooling & Host Tools* + *Best Codelab/Tutorial*).

- **Developer Codelab:** [CODELAB.md](CODELAB.md)
- **4-Screen Titanium Host Studio:** Open `dashboard.html` (or `index.html`) — includes Exact RTA Terminal, Hyperperiod Gantt Timeline, Mutex Deadlock Graph, and `ClockCycles()` Jitter Telemetry.
- **Motion-Graphics Video Intro:** `intro.html`

---

## The Problem in 10 Seconds

1. **Simple CPU averages lie:** A QNX 8.0 system running at `45%` CPU can still crash if a low-priority task holds a shared mutex (`Priority Inversion`), stalling a safety-critical high-priority control loop past its deadline.
2. **Conservative bounds reject valid designs:** Classic Liu-Layland ($n(2^{1/n}-1)$) rejects valid harmonic task sets at $91.7\%$ CPU, while circular mutex waits silently freeze targets.
3. **QNXSched solves both mathematically on the host:** Fixed-point Response-Time Analysis (RTA), Hyperbolic Utilization bounds, DFS Wait-For deadlock detection, and `ClockCycles()` jitter analysis compiled cleanly in zero-heap C++17 (`g++` & `qcc -Vgcc_ntox86_64`).

---

## Architecture Diagram

```mermaid
flowchart TD
    A["QNX Task Set (WCET C_i, Period T_i, Prio, Mutex Hold/Wait)"] --> B["1. Wait-For DFS Cycle Detector (hold_mutex <-> wait_mutex)"]
    B -->|"Deadlock Cycle"| F["REJECT: UNSCHEDULABLE DEADLOCK"]
    B -->|"Acyclic"| C["2. Sync Protocol Blocking B_i (NONE vs PTHREAD_PRIO_INHERIT vs IPCP)"]
    C --> D["3. Fixed-Point RTA: R_i(k+1) = C_i + B_i + Sum ceil(R_i/T_j)*C_j"]
    D -->|"R_i <= D_i"| E["VERIFIED SCHEDULABLE + Hyperperiod Gantt + JSON Export"]
    D -->|"R_i > D_i"| G["DEADLINE MISS TRAP (With Exact Preemption Trace)"]
```

---

## Complete Mathematical Formulations

1. **Liu-Layland & Hyperbolic Utilization Bounds:**
   $$U = \sum_{i=1}^n \frac{C_i}{T_i} \le n\left(2^{1/n} - 1\right), \qquad \prod_{i=1}^n \left(\frac{C_i}{T_i} + 1\right) \le 2$$
2. **Exact Iterative Fixed-Point Response-Time Analysis (RTA):**
   $$R_i^{(k+1)} = C_i + B_i + \sum_{j \in hp(i)} \left\lceil \frac{R_i^{(k)}}{T_j} \right\rceil C_j$$
3. **QNX `ClockCycles()` Jitter Conversion (`__int128` Nanosecond Parity):**
   $$\Delta t_{\text{ns}} = \frac{\Delta C \cdot 10^9}{\text{SYSPAGE\_ENTRY}(qtime)\to\text{cycles\_per\_sec}}$$

---

## Verified Today (`8/8` C++17 Suites Passing)

| Verification Case | Expected Mathematical Result | Status |
| :--- | :--- | :---: |
| Exact RTA Baseline (`U=69.0%`) | `R1=2000us, R2=8000us <= 10000us` | `[PASS]` |
| Harmonic High-Util (`U=91.7% > 77.98%`) | Naive Liu-Layland rejects, Exact RTA proves `R3=11000us <= 12000us` | `[PASS]` |
| CPU Overload (`U=110%`) | `R2 > 10000us` catches deadline miss | `[PASS]` |
| Mars Pathfinder Priority Inversion | `NONE_UNBOUNDED` inflates `B=5400us` (Miss); `PTHREAD_PRIO_INHERIT` caps `B=400us` (Pass) | `[PASS]` |
| Circular Mutex Wait-For Deadlock | DFS detects `M0 <-> M1` cycle fail-closed | `[PASS]` |
| Hyperperiod Gantt + `ClockCycles()` Jitter | Zero deadline misses across RM schedule; `max_jitter = 2500 ns` | `[PASS]` |

---

## Build & Run

```bash
make test                         # Compiles with g++ -std=c++17 -O3 -Wall -Wextra -Werror & runs 8/8 tests
make host && ./build/qnx_sched --json
make qnx                          # Native QNX SDP 8.0 target: qcc -Vgcc_ntox86_64
```
