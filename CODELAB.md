# Building a Formal Response-Time & Priority-Inversion Host Verifier for QNX 8.0

**Track:** Developer Tooling & Host Tools · **Target:** BlackBerry QNX Neutrino 8.0 (`qcc -Vgcc_ntox86_64`) & Host C++17 (`g++ -std=c++17 -O3`)

In hard real-time QNX 8.0 development, total CPU utilization $U < 70\%$ does **not** guarantee deadline safety if mutex locking triggers Mars-Pathfinder-style unbounded priority inversion. In this Codelab, you will build and verify **QNXSched**, a zero-heap-allocation C++17 schedulability verifier.

## Step 1: Dual-Target QNX 8.0 & Host Clock Calibration (`src/qnx_sched.cpp`)
Uses `ClockCycles()` + `SYSPAGE_ENTRY(qtime)->cycles_per_sec` under `#ifdef __QNXNTO__`, paired with widened `__int128` nanosecond conversion and deterministic host `steady_clock` parity when compiled with `g++ -std=c++17 -O3`.

## Step 2: Liu-Layland vs. Exact Fixed-Point Response-Time Analysis (RTA)
We iterate exact preemption interference until convergence $R_i^{(k+1)} == R_i^{(k)}$ or $R_i > D_i$:
$$R_i^{(k+1)} = C_i + B_i + \sum_{j \in hp(i)} \left\lceil \frac{R_i^{(k)}}{T_j} \right\rceil C_j$$
Harmonic task sets at $91.7\%$ CPU fail the pessimistic $77.98\%$ Liu-Layland test yet are proven $100\%$ schedulable by exact fixed-point RTA.

## Step 3: Priority Inversion Blocking Bound ($B_i$) & DFS Deadlock Detection
Compares `NONE_UNBOUNDED` mutexes (where medium-priority preemption inflates $B_i$) against QNX `PTHREAD_PRIO_INHERIT`, while running a zero-allocation DFS Wait-For graph over `hold_mutex` / `wait_mutex` edges to trap circular deadlocks immediately.

## Step 4: Run Tests & Build
```bash
make test    # Windows MinGW: mingw32-make test
make host && ./build/qnx_sched --json
make qnx     # QNX SDP 8.0 cross-compile via qcc -Vgcc_ntox86_64
```
