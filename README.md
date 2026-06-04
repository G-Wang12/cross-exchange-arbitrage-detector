# cross-exchange-arbitrage-detector

C++20 replay of **IEX DEEP** market data from a **`.pcap`** file: parse → order books → arbitrage checks → optional terminal dashboard.

You provide the capture (this repo does not ship one). Details: [docs/TECHNICAL.md](docs/TECHNICAL.md).

---

## 1. Install (macOS)

```bash
brew install libpcap cmake
```

---

## 2. Build

**Replay only:**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

**Replay + dashboard (`--tui`):**

```bash
cmake -S . -B build-ui -DCMAKE_BUILD_TYPE=Release -DCXARB_BUILD_UI=ON
cmake --build build-ui
```

Optional: `ctest --test-dir build` or `ctest --test-dir build-ui`

---

## 3. Get a pcap

1. Download IEX DEEP capture (often a **`.gz`** file).
2. Decompress — do not just rename:

   ```bash
   gunzip -k your-file.pcap.gz
   ```

3. Put the result in `data/` (folder is gitignored):

   ```text
   data/my-capture.pcap
   ```

4. Check port (IEX DEEP is often **10378**):

   ```bash
   tcpdump -r data/my-capture.pcap -n udp 2>/dev/null | head -3
   ```

---

## 4. Run

From the repo root. Use **`build-ui`** if you built with UI; otherwise **`build`**.

**Text summary when done:**

```bash
./build-ui/src/cxarb_sim data/my-capture.pcap --port 10378 --max 50000
```

**Live dashboard** — use **Terminal.app** or **iTerm** (not all IDE terminals work):

```bash
./build-ui/src/cxarb_sim data/my-capture.pcap --port 10378 --max 50000 --tui
```

Press **`q`** to quit. Add **`--mode realtime`** to pace replay to wall clock (slower, more “live”).

**First-time smoke test** (no pcap): `ctest --test-dir build-ui`

---

## Common flags

| Flag | Meaning |
|------|---------|
| `--port 10378` | UDP port filter (`0` = all UDP) |
| `--max N` | Stop after N packets (`0` = whole file) |
| `--mode realtime` | 1× wall-clock replay |
| `--tui` | Fullscreen UI (needs `CXARB_BUILD_UI=ON`) |
| `--help` | Usage |

---

## What you should see

- **Text run:** `Replay complete` with non-zero `deep_datagrams` / `deep_messages`.
- **TUI:** Counters move during replay; then `[REPLAY DONE]`. Unthrottled + small `--max` finishes in seconds — use `--mode realtime` for longer playback.

`arb_opportunities: 0` is normal: both books use the same feed unless you add demo offsets (`--baseline-ask-offset`).

---

## Docs

[docs/TECHNICAL.md](docs/TECHNICAL.md) — architecture, message types, compliance, limitations.
