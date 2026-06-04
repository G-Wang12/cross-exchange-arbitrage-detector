# cross-exchange-arbitrage-detector

Low-latency, cross-exchange equity arbitrage detector in **C++20**. Market data is replayed from historical **`.pcap`** captures of **IEX DEEP** (Depth of Book) UDP feeds—not live websockets—to simulate a high-frequency trading environment.

## Architecture constraints

| Constraint | Approach |
|------------|----------|
| Zero-allocation hot path | Pre-allocated buffers; no heap on network / book threads after init |
| Lock-free concurrency | SPSC ring buffers with acquire/release ordering |
| Cache locality | Flat, contiguous structures; 64-byte alignment |
| UI | FTXUI TUI (optional) or WebSocket frontend — Step 6 |

## Components (incremental build)

1. **Replay** — `libpcap`, UDP extraction, replay clock  
2. **Parser** — Zero-copy IEX-TP / IEX DEEP  
3. **Concurrency** — SPSC queues  
4. **Order book** — Pre-allocated L2 + local NBBO  
5. **Arbitrage** — Detection + telemetry atomics  
6. **UI** — FTXUI @ 60fps  

For architecture, data flow, API reference, constraint mapping, and **how to obtain pcap captures**, see **[docs/TECHNICAL.md](docs/TECHNICAL.md)**.

## Layout

```
include/cxarb/     Public headers (replay, parser, concurrency, orderbook, arbitrage, telemetry)
src/               Library implementation + cxarb_sim binary
tests/             GoogleTest
cmake/             Dependencies (gtest, libpcap, FTXUI)
docs/              Technical documentation (TECHNICAL.md)
```

## Build

**Requirements:** CMake ≥ 3.20, C++20 compiler, `pkg-config` (for libpcap discovery).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
./build/src/cxarb_sim
```

**Options:**

| CMake option | Default | Description |
|--------------|---------|-------------|
| `CXARB_BUILD_TESTS` | ON | GoogleTest via FetchContent |
| `CXARB_BUILD_UI` | OFF | FTXUI TUI (`cxarb_tui`) — Step 6 |
| `CXARB_REQUIRE_LIBPCAP` | OFF | Fail configure if libpcap missing |

**libpcap (macOS):** `brew install libpcap`

**UI (Step 6):** `cmake -S . -B build -DCXARB_BUILD_UI=ON`

## Replay CLI (Step 1)

```bash
./build/src/cxarb_sim capture.pcap --mode unthrottled --port 14310 --max 0
```

| Flag | Description |
|------|-------------|
| `--mode unthrottled` | Full-speed backtest (default) |
| `--mode realtime` | Wall-clock 1× pacing from capture timestamps |
| `--port N` | UDP port filter (default `14310`, IEX DEEP); `0` = all UDP |
| `--max N` | Stop after N delivered packets |

## Status

**Step 1 complete** — offline pcap replay, zero-copy UDP extraction, realtime/unthrottled modes. **Step 2** (IEX DEEP parser) is next.
