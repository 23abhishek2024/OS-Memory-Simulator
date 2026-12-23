# OS Memory Simulator — Virtual Memory & Page Replacement Engine

[![C++14](https://img.shields.io/badge/Language-C%2B%2B14-blue.svg)](https://isocpp.org/)
[![OS-Concepts](https://img.shields.io/badge/Domain-OS%20Memory%20Management-purple.svg)](https://en.wikipedia.org/wiki/Virtual_memory)
[![License](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A clean, high-performance **Virtual Memory Simulator & Page Replacement Engine** in modern C++. Designed to demonstrate operating system memory management principles, including **demand paging, address translation (VPN to PFN), TLB caching, page fault handling, and Bélády's anomaly verification**.

---

## 🌟 Key Features

- **Demand Paging & Page Fault Handling**: Simulates the MMU interrupt cycle, page table updates, frame allocation, and simulated swap disk latency.
- **Address Translation Pipeline**: Translates Virtual Address $(\text{VPN} + \text{Offset})$ to Physical Address $(\text{PFN} + \text{Offset})$ with TLB caching.
- **$O(1)$ LRU & LFU Implementations**: Uses a custom **Doubly Linked List** and **Hash Maps** for constant-time $O(1)$ access, promotion, and eviction.
- **Clock (Second Chance)**: The reference-bit approximation of LRU that real operating systems use.
- **Bélády's Anomaly Verification**: Shows that increasing FIFO frames from 3 to 4 makes page faults **increase from 9 to 10**, and checks in code that LRU and Optimal (stack algorithms) never get worse — on the classic string and on 200 random strings.
- **Comprehensive Benchmarks**: Evaluates **7 algorithms — FIFO, LIFO, LRU, LFU, MFU, Optimal and Clock** — on the same reference string.
- **Dual Interface**: Interactive terminal CLI (with live ASCII memory frame state tables) and a clean web dashboard (`web/index.html`) that runs the same replacement rules live in the browser (step-by-step simulator, Bélády chart and 7-algorithm benchmark). `web/parity.test.js` checks that the dashboard gives the same answers as the C++ tests.

---

## 🛠️ Tech Stack & Data Structures

- **Language**: Modern C++ (C++14)
- **Data Structures**:
  - `DoublyLinkedList<T>`: Handcrafted templated doubly linked list supporting $O(1)$ node detachment, prepend, append, and move-to-front.
  - `std::unordered_map`: Hash map for $O(1)$ page lookups in LRU, LFU, and Page Table.
  - `Frequency Buckets`: Hash map of doubly linked lists for $O(1)$ LFU frequency updates.
- **OS Concepts**: Virtual Memory, Translation Lookaside Buffer (TLB), Page Table Entries (PTE), Page Fault Interrupts, Dirty Writebacks.

---

## 📊 Algorithmic Complexity

| Algorithm | Access Time | Eviction Time | Space Complexity | Description |
| :--- | :---: | :---: | :---: | :--- |
| **FIFO** | $O(1)$ | $O(1)$ | $O(F)$ | Evicts the earliest arrived page in physical memory. |
| **LIFO** | $O(1)$ | $O(1)$ | $O(F)$ | Doubly Linked List used as a stack; evicts the most recently loaded page. |
| **LRU** | **$O(1)$** | **$O(1)$** | $O(F)$ | Custom Doubly Linked List + Hash Map; evicts least recently accessed page. |
| **LFU** | **$O(1)$** | **$O(1)$** | $O(F)$ | Frequency buckets + Doubly Linked List; evicts least frequently referenced page. |
| **MFU** | $O(1)$ | $O(F)$ | $O(F)$ | Evicts the most frequently used page (tie: least recently used). |
| **Optimal (OPT)** | $O(1)$ | $O(F)$ | $O(N + F)$ | Next uses precomputed in one $O(N)$ backward pass; evicts the page used farthest in the future (theoretical minimum). |
| **Clock** | $O(1)$ | $O(F)$ worst | $O(F)$ | Second chance: skips frames whose reference bit is set. |

---

## 🔬 Bélády's Anomaly Verification

Using the canonical sequence: `1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5`

```
Frames    FIFO Faults   LRU Faults    OPT Faults    Bélády Anomaly Status
------------------------------------------------------------------------
2         12            12            9             
3         9             10            7             
4         10            8             6             <-- * ANOMALY DETECTED (+1 fault)! *
5         5             5             5             
6         5             5             5             
```

- **Why it happens**: FIFO does not satisfy the *Stack Inclusion Property* ($S_m \not\subseteq S_{m+1}$).
- **Stack Algorithms**: LRU and Optimal guarantee monotonic non-increasing faults as frame capacity grows.

---

## 📂 Project Structure

```
os_project/
│
├── include/
│   ├── DoublyLinkedList.hpp    # Handcrafted O(1) Doubly Linked List template
│   ├── PageReplacement.hpp     # Base class & algorithms (FIFO, LIFO, LRU, LFU, MFU, Optimal, Clock)
│   └── VirtualMemory.hpp       # Demand Paging, Page Table, TLB & Belady's Anomaly
│
├── src/
│   ├── PageReplacement.cpp     # Implementation of all 7 replacement algorithms
│   ├── VirtualMemory.cpp       # Implementation of Virtual Memory & Belady Anomaly
│   └── main.cpp                # Interactive CLI menu & benchmark comparisons
│
├── web/                        # Web Visualizer Dashboard
│   ├── index.html              # Clean HTML
│   ├── style.css               # Styling & frame animations
│   ├── app.js                  # Simulation & canvas chart logic
│   └── parity.test.js          # Node check: dashboard answers = C++ answers
│
├── build.ps1                   # Build script
├── Makefile                    # Cross-platform build file
├── README.md                   # Project documentation
└── .gitignore
```

---

## 🚀 How to Compile & Run

### 1. Single Command Build
```powershell
# Using PowerShell build script:
.\build.ps1

# Or standard g++ command:
g++ -std=c++14 -O2 -Iinclude src/PageReplacement.cpp src/VirtualMemory.cpp src/main.cpp -o vmem_simulator.exe
```

### 2. Run
```powershell
.\vmem_simulator.exe

# Or run automated tests / verification directly:
.\vmem_simulator.exe --test      # Runs the 13 built-in tests (exit code 1 if any fail)
.\vmem_simulator.exe --belady    # Runs Bélády's anomaly verification
.\vmem_simulator.exe --benchmark # Runs benchmark comparison
.\vmem_simulator.exe --demo      # Runs full tour
```

---

### 3. Tests

- `--test` runs 13 checks: the linked list, textbook fault counts for all 7 algorithms (OPT 9, LFU 11, LRU 12, LIFO 12, MFU 12, Clock 14, FIFO 15), LIFO/LFU/MFU/Clock victim choice, dirty write-backs, Bélády's anomaly, the stack property on 200 random strings, fast Optimal against a brute-force Optimal, address translation, Optimal inside the engine, and rejecting 0 frames.
- `node web/parity.test.js` checks the web dashboard against the same answers.
- GitHub Actions (`.github/workflows/ci.yml`) builds with `-Wall -Wextra -Werror`, runs the tests (also with AddressSanitizer/UBSan) and the web check on every push and pull request.

---

## 📜 License
Distributed under the [MIT License](LICENSE).
