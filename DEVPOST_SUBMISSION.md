# QNXSched — Devpost Submission Package (Developer Tooling & Host Tools)

## Project Title
**QNXSched Studio**

## Elevator Pitch
Formal Response-Time Analysis (RTA), Priority-Inversion Blocking & Mutex Deadlock Host Verifier for BlackBerry QNX 8.0.

## Category
**Developer Tooling & Host Tools** (eligible for Grand Prize, Best Codelab via `CODELAB.md`, Best Use of QNX-specific Tech via `ClockCycles()` / `PTHREAD_PRIO_INHERIT` / `qcc`).

## Key Proof Points
- Dual-target zero-heap C++17 engine (`qcc -Vgcc_ntox86_64` & `g++ -std=c++17 -O3 -Wall -Wextra -Werror`).
- Exact iterative fixed-point RTA ($R_i = C_i + B_i + \sum \lceil R_i/T_j \rceil C_j$), Liu-Layland vs. Hyperbolic bounds, DFS Wait-For deadlock detector, and discrete hyperperiod Gantt simulation.
- 4-screen Titanium Web Studio (`dashboard.html`) + complete ISO 26262-grade developer tutorial (`CODELAB.md`).
