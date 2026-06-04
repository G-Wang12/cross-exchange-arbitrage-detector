# Technical documentation

This document describes what is implemented today, how the pieces fit together, and how the design aligns with the long-term HFT-style constraints. For build commands and CLI usage, see [README.md](../README.md).

## Project status

| Step | Component | Status |
|------|-----------|--------|
| 0 | CMake scaffold, placeholders, GoogleTest | Done |
| 1 | Pcap replay + UDP extraction | **Done** |
| 2 | IEX-TP / IEX DEEP parser | Placeholder headers only |
| 3 | SPSC queues | Placeholder |
| 4 | L2 order book | Placeholder |
| 5 | Arbitrage + telemetry | Placeholder |
| 6 | FTXUI / visualization | Placeholder |

Only the **replay** layer is functional code. Everything else exists as empty translation units and header stubs so later steps can land without reshaping the tree.

---

## End-to-end data flow (current)

```mermaid
flowchart LR
    PCAP[".pcap file"]
    LIB["libpcap\npcap_open_offline"]
    NEXT["pcap_next_ex"]
    ETH["extract_udp_payload\nEthernet → IPv4 → UDP"]
    FILTER["Port filter\noptional"]
    CLOCK["Replay clock\noptional sleep"]
    CB["PacketHandler callback\nUdpPacketView"]
    SIM["cxarb_sim\n(diagnostics)"]

    PCAP --> LIB --> NEXT --> ETH --> FILTER --> CLOCK --> CB --> SIM
```

In production shape (Steps 2–5), the callback will not print stats in `main`; it will push fixed-size events into an SPSC queue consumed by a parser/book thread. Step 1 deliberately stops at **raw UDP payload delivery**.

---

## Repository layout

```
cross-exchange-arbitrage-detector/
├── CMakeLists.txt              # C++20, options, subdirs
├── cmake/Dependencies.cmake    # GoogleTest, libpcap, FTXUI (optional)
├── include/cxarb/
│   ├── version.hpp
│   └── replay/                 # Step 1 — public API
│       ├── replay_mode.hpp
│       ├── udp_packet_view.hpp
│       ├── udp_extract.hpp
│       └── pcap_reader.hpp
│   ├── parser/                 # Step 2 stub
│   ├── concurrency/            # Step 3 stub
│   ├── orderbook/              # Step 4 stub
│   ├── arbitrage/              # Step 5 stub
│   └── telemetry/              # Step 5–6 stub
├── src/
│   ├── replay/
│   │   ├── udp_extract.cpp
│   │   └── pcap_reader.cpp     # Compiled only with CXARB_HAS_LIBPCAP
│   ├── main.cpp                # cxarb_sim CLI
│   └── …/*_placeholder.cpp
├── tests/
│   ├── smoke_test.cpp
│   └── replay/
│       ├── udp_extract_test.cpp
│       └── pcap_reader_test.cpp
└── docs/
    └── TECHNICAL.md            # This file
```

### Build targets

| Target | Type | Purpose |
|--------|------|---------|
| `cxarb` | Static library | Core code; replay implemented, rest stubbed |
| `cxarb_sim` | Executable | Offline replay CLI |
| `cxarb_tests` | Executable | GoogleTest suite |
| `cxarb_tui` | Executable | Only if `-DCXARB_BUILD_UI=ON` (Step 6) |

### CMake / preprocessor

- **`CXARB_HAS_LIBPCAP`**: Defined on `cxarb` when libpcap is found. Gates `PcapReader` and `pcap_reader.cpp`.
- **`CXARB_REQUIRE_LIBPCAP`**: Optional; fails configure if libpcap is missing (default OFF).
- libpcap is discovered via `pkg-config`, with a fallback `find_path` / `find_library` for Homebrew paths on macOS.

---

## Architectural constraints (how Step 1 respects them)

### Zero-allocation hot path (partial — replay loop)

Goal: after initialization, the network/replay path must not call `new`, `malloc`, `vector::push_back`, or construct `std::string`.

**What Step 1 does:**

| Phase | Allocations allowed? | Notes |
|-------|----------------------|-------|
| `open()` | Yes (libpcap internal) | Setup; not hot path |
| `replay()` loop | **No heap in our code** | Only stack locals, counters, and pointers into libpcap’s buffer |
| Callback | Must be `noexcept` | No exceptions across the hot boundary |

**What Step 1 does not yet guarantee:**

- `cxarb_sim` uses `std::cout` / `std::string_view` in `main` for CLI — acceptable for a diagnostic binary, not the future book thread.
- Realtime mode calls `std::this_thread::sleep_until` (OS scheduler), not heap.

### Lock-free concurrency

Not used yet. Step 3 will connect replay output to downstream threads via SPSC rings.

### Cache locality

Not applied yet to order books. `UdpPacketView` is a small POD struct (good for passing by const reference). Step 4 will introduce `alignas(64)` book arrays.

---

## Replay layer reference

### `ReplayMode`

```cpp
enum class ReplayMode : std::uint8_t {
    Unthrottled,  // Process as fast as possible (backtest)
    Realtime,     // Wall-clock 1× from capture timestamps
};
```

**Realtime pacing:** On the first delivered packet, record `first_capture_ns` and `replay_start = steady_clock::now()`. For each later packet, compute `target = replay_start + (capture_ns - first_capture_ns)` and sleep until that instant if the wall clock is behind. This is coarse (microsecond capture resolution, millisecond-grade sleep) but sufficient for demo replay.

### `UdpPacketView`

Non-owning view passed to the handler:

| Field | Meaning |
|-------|---------|
| `payload` / `payload_len` | UDP datagram body (where IEX-TP / DEEP bytes live) |
| `src_port` / `dst_port` | Host-order UDP ports |
| `capture_ns` | Pcap timestamp as nanoseconds since Unix epoch |
| `wire_len` | Original on-wire length (`pkthdr.len`) |

**Lifetime:** Pointers refer to libpcap’s per-packet buffer. They are invalid after the handler returns and before the next `pcap_next_ex` call. Downstream parsers must copy or process synchronously unless they queue a fixed-size copy (Step 3).

### `extract_udp_payload()`

Parses a single captured frame. Supported today:

- Datalink: **`DLT_EN10MB` (1)** — Ethernet II
- Optional **802.1Q VLAN** (ethertype `0x8100`, then inner ethertype)
- **IPv4** only (ethertype `0x0800`, protocol UDP `17`)
- **UDP** length taken from the UDP header (not IP total length)

Returns `UdpExtractResult` with status `Ok`, `Truncated`, `NotUdp`, or `UnsupportedLink`. On `Ok`, `payload` points into `frame` (zero-copy).

**Not yet supported:** IPv6, Linux cooked capture (`DLT_LINUX_SLL`), radiotap, etc. Real IEX capture environments should be confirmed against `pcap_datalink()`; extending the parser is localized to `udp_extract.cpp`.

### `PcapReader`

```cpp
class PcapReader {
public:
    using PacketHandler = void (*)(void* user_data, const UdpPacketView& packet) noexcept;

    PcapReaderError open(const PcapReplayConfig& config) noexcept;
    PcapReaderError replay(PacketHandler handler, void* user_data) noexcept;
    // close(), stats(), datalink(), last_error()
};
```

**`PcapReplayConfig`:**

| Field | Default | Role |
|-------|---------|------|
| `path` | — | `.pcap` / `.pcapng` file (C string; must outlive `open`) |
| `mode` | `Unthrottled` | Replay clock |
| `udp_port_filter` | `0` | `0` = all UDP; else match src **or** dst |
| `max_packets` | `0` | `0` = entire file; else stop after N deliveries |

**`ReplayStats`:** Counts for total frames, UDP parses, delivered callbacks, port-filter drops, and non-UDP/truncated skips.

**Errors:** `NotConfigured`, `OpenFailed`, `ReplayFailed`. Human-readable via `to_string()` and `last_error()`.

**Header design:** `pcap_t*` is stored as `void*` in the header so consumers do not include `<pcap.h>`. Implementation is confined to `pcap_reader.cpp`.

### libpcap usage

- **Open:** `pcap_open_offline(path, errbuf)` — stack `errbuf` only at open time.
- **Read:** `pcap_next_ex` (portable; avoids macOS/Linux `pcap_next` signature differences).
- **EOF handling:** Return `0` = EOF, `-2` = break. Some macOS builds return `-1` with an **empty** `pcap_geterr()` at EOF; we treat that as EOF, not failure.

### IEX DEEP port default

`cxarb_sim` defaults `--port` to **14310**, a common IEX DEEP UDP port. Use `--port 0` to deliver all UDP packets in the capture (useful for debugging non-IEX traffic).

---

## Simulator (`cxarb_sim`)

Thin CLI over `PcapReader`:

```text
cxarb_sim <pcap-file> [--mode unthrottled|realtime] [--port PORT] [--max N]
```

The sample handler sums `payload_len` for a sanity check and prints `ReplayStats`. Step 2 will replace this with parser invocation.

---

## Tests

| Test | What it proves |
|------|----------------|
| `CxarbSmoke.*` | Library links, version string |
| `UdpExtract.*` | Synthetic Ethernet/IPv4/UDP frame parsing, VLAN ethertype rejection paths, truncation |
| `PcapReader.ReplaysWrittenPcap` | Writes a minimal classic pcap (24-byte global header + record + 46-byte frame), replays one UDP packet on port 14310 |
| `PcapReader.OpenFailsOnMissingFile` | Error path for bad path |

Tests compile `udp_extract` even without libpcap; pcap integration tests require `CXARB_HAS_LIBPCAP`.

---

## Planned integration (Steps 2–6)

```mermaid
flowchart TB
    subgraph step1 [Step 1 — done]
        R[PcapReader]
        U[UDP payload view]
    end
    subgraph step2 [Step 2]
        P[IEX DEEP parser\nAdd / Modify / Execute]
    end
    subgraph step3 [Step 3]
        Q[SPSC queue]
    end
    subgraph step4 [Step 4]
        B[L2 order book\nlocal NBBO]
    end
    subgraph step5 [Step 5]
        A[Arbitrage detector]
        M[Atomic metrics]
    end
    subgraph step6 [Step 6]
        T[FTXUI @ 60fps]
    end

    R --> U --> P --> Q --> B --> A
    M --> T
    B --> A
```

The parser (Step 2) will read directly from `UdpPacketView::payload` without copying message bodies when messages are fully contained in one datagram. The book (Step 4) will apply Add/Modify/Execute to pre-allocated level arrays. Arbitrage (Step 5) will compare local NBBO against baseline books.

---

## Obtaining sample data

This repository **does not ship real market-data captures**. Tests use **synthetic** Ethernet/IPv4/UDP frames generated in code. Anything you replay in anger must come from your own environment.

### Why nothing is checked in

- Captures are large and change daily.
- Feed data is usually **license-bound** (IEX, vendors, or your firm’s compliance rules).
- `.gitignore` excludes `*.pcap` and `*.pcapng` so local files are not committed by accident.

A common local convention (optional, not created by the build):

```text
data/                    # gitignored if you add *.pcap at repo root patterns
  2025-06-03-deep.pcap   # your recordings — never commit without approval
```

### Sources of real `.pcap` files

| Source | Typical use |
|--------|-------------|
| **Self-capture** | You have DEEP (or a tap) in a permitted network; record UDP on the feed NIC. |
| **Internal storage** | Firm archive of production or UAT captures (NAS, object store, replay lab). |
| **Vendor / exchange** | Licensed sample files from a connectivity or market-data provider (read their ToS). |

We do **not** download, host, or wire up an automatic fetch. `cxarb_sim` only accepts a **path you provide**.

### Recording a capture (self-capture sketch)

Requirements: rights to receive the feed, capture on the correct interface/VLAN, and enough disk (DEEP can be **very** large intraday).

1. Identify the NIC and multicast/unicast route for IEX DEEP in your environment (colocation doc or network team).
2. Confirm the **UDP port** in use (this project defaults to **14310** in the CLI; your capture may differ—check IEX connectivity for your channel).
3. Record with root/capabilities as required by your OS, e.g.:

```bash
# Example only — adjust interface, host filter, and output path
sudo tcpdump -i eth0 -s 0 -w data/iex-deep-$(date +%Y%m%d).pcap udp port 14310
```

`dumpcap` (Wireshark) is equivalent for `.pcapng`. Prefer **snaplen 0** (full packets) so UDP payloads are not truncated.

4. Copy the file to the machine running `cxarb_sim` and replay:

```bash
./build/src/cxarb_sim data/iex-deep-20250603.pcap --port 14310 --max 1000
```

Use `--port 0` to count **all** UDP packets if you are unsure of the port, then narrow the filter once you inspect ports (e.g. `tcpdump -r file.pcap -n | head`).

### Verifying a file before Step 2

Until the IEX DEEP parser exists, success means the **replay pipeline** sees UDP traffic:

- `frames_delivered` > 0 with the correct `--port`
- `frames_parse_skip` high → often wrong datalink (non-Ethernet pcap) or mostly non-UDP traffic
- `OpenFailed` → bad path or corrupt file

After Step 2, the same file should drive Add/Modify/Execute parsing; malformed or truncated payloads will show up in parser stats (to be added).

### Compliance

Do not commit captures to a public repo. Do not replay production feeds in unapproved environments. IEX and other venues publish [market data products and policies](https://www.iexexchange.io/products/market-data-deep); your legal/compliance team owns entitlement and retention rules.

---

## Known limitations

1. **IPv4 Ethernet only** in `extract_udp_payload`.
2. **Single-threaded replay** — no SPSC handoff yet.
3. **No IEX parsing** — payload bytes are opaque.
4. **Realtime clock** — best-effort wall-clock sleep, not TSC-calibrated.
5. **libpcap optional at configure time** — without it, `cxarb_sim` exits with a message to install libpcap.
6. **No bundled historical captures** — see [Obtaining sample data](#obtaining-sample-data).

---

## References

- [IEX DEEP specification](https://www.iexexchange.io/products/market-data-deep) (message formats for Step 2)
- [libpcap](https://www.tcpdump.org/manpages/pcap.3pcap.html)
- Pcap datalink types: `DLT_EN10MB` = 1 (Ethernet)
