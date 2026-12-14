# debug_tech2_can — Isolated Tech 2 I-Bus / P-Bus Bridge Debugger

This folder holds instrumented, isolated copies of the three firmwares. They are used **only** to debug the
**Tech 2 ↔ embedded CANdi ↔ Dual-C6 (I-Bus 33.333 k / P-Bus 500 k)** path. Nothing in `firmware/`, `README.md`,
`icm2_ui.*`, `sid_renderer.*`, `sd_logger.*`, `usb_slcan_cli.*` or `display_hw.*` was modified.

- Bug/mismatch checklist: [FINDINGS.md](FINDINGS.md). **Nothing has been fixed yet.**
- Every added line is tagged with `T2DBG` (S3), `C2DBG` (C6_2) or `C1DBG` (C6_1). Search for those tags to review the diff.
  Apart from logging, the only behavioural change is the S3 polling `ICM_MSG_BUS_DIAG` every 2 s (`diagpoll 0` turns it off).

## Layout

| Path | Contents |
|------|----------|
| `user_config.h`, `shared_protocol.h` | Unmodified copies so the `../../` includes resolve |
| `firmware/s3_t2dbg/` | **New** `s3_t2dbg.ino` that boots straight into Tech 2 + CANdi (no ICM2 UI, no NVS flag, no SD logger, no SLCAN), plus instrumented `tech2_mode.cpp`, new `t2dbg_trace.h`, and unmodified copies of `display_hw.*`, `shared_state.*` and `src/musashi/` |
| `firmware/c6_ibus_rtc_dbg/` | C6_2 copy with instrumented `ibus_driver.*`, `icm2_emulator.cpp` (CAN_FRAME / HV-wake / ACK) and `.ino` (summary that FLASH_SAFE does not mute) |
| `firmware/c6_pbus_hpd_dbg/` | C6_1 copy with instrumented `pbus_driver.*` (CAN_FRAME / ACK / stream) and `.ino` summary |

All three build cleanly with `esp32:esp32` 3.3.12 (S3 64 % flash, C6s 26–28 %).

## Build & flash (same order as BUILD_AND_FLASH.md: leaf → middle → master)

```powershell
$cli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
& $cli compile --fqbn esp32:esp32:esp32c6:CDCOnBoot=cdc debug_tech2_can/firmware/c6_pbus_hpd_dbg
& $cli upload  --fqbn esp32:esp32:esp32c6:CDCOnBoot=cdc -p COMx debug_tech2_can/firmware/c6_pbus_hpd_dbg
& $cli compile --fqbn esp32:esp32:esp32c6:CDCOnBoot=cdc debug_tech2_can/firmware/c6_ibus_rtc_dbg
& $cli upload  --fqbn esp32:esp32:esp32c6:CDCOnBoot=cdc -p COMy debug_tech2_can/firmware/c6_ibus_rtc_dbg
& $cli compile --fqbn esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=cdc debug_tech2_can/firmware/s3_t2dbg
& $cli upload  --fqbn esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=cdc -p COMz debug_tech2_can/firmware/s3_t2dbg
```

The S3 needs the same SD content as normal Tech 2 mode (`/tech2/eprom.bin`, the PCMCIA `.bin`, `candi.bin`).
Typing `quit`/`icm2` (or the EXIT hold) restarts the S3, and this build boots straight back into Tech 2. To return to normal operation, re-flash `firmware/s3_master`.

## Capture: 3 USB serial monitors at 115200 (S3, C6_2, C6_1)

```powershell
& $cli monitor -p COMz -c baudrate=115200 | Tee-Object s3.log
& $cli monitor -p COMy -c baudrate=115200 | Tee-Object c6_2.log
& $cli monitor -p COMx -c baudrate=115200 | Tee-Object c6_1.log
```

### S3 serial commands (typed into the S3 monitor)
| Cmd | Effect |
|-----|--------|
| `dbg 0` / `dbg 1` / `dbg 2` / `dbg 3` | Per-frame `[H4 RX]`/`[H4 READ]` logging: off / diag IDs only (≥0x500, ≤0x10F, 0x240–0x25F) / every frame on every bus (+ `[H4 IRQ]`, floods at P-Bus rates) / **every I-Bus frame + P-Bus diag IDs (default)** |
| `regs` | Dumps all 3 SJA1000 register files, ACR/AMR, FIFO state, QSM wake pins, PFPAR IRQ routing |
| `sum` | Prints the per-hop summary now (it also prints every 5 s) |
| `diagpoll 0/1` | Stops/starts the 2 s `BUS_DIAG` poll to the C6s |
| `enter`, `exit`, `up`, `down`, `yes`, `no`, `0`-`9`, … | Tech 2 keys (unchanged) |

## Log tag reference

| Tag | MCU | Meaning |
|-----|-----|---------|
| `[T2DBG][H1 U2C]` / `[H1 C2U]` | S3 | One Tech 2→CANdi UART frame (queued / **DROPPED**) / one CANdi→Tech 2 SCI frame (up to BREAK) |
| `[T2DBG][H1 TPU]` / `[H1 XPT]` / `[H1 CANDI]` | S3 | TPU ch15 presence announce/reset, crosspoint UART-B connect state, dual-CPU CANdi activation |
| `[T2DBG][H2 CFG]` | S3 | SJA1000 MOD change with full config: BTR (+ decoded bit rate and **MATCH/MISMATCH** vs the RX path), CDR, IER, OCR, ACR/AMR (+ decoded single-filter id/mask), plus a dual-filter warning |
| `[T2DBG][H2 TXREQ]` / `[H2 TXREJ]` / `[H2 ABORT]` | S3 | CANdi TX request (chip, ticket, id, dlc, data, hvWakeCap, PORTQS/DDRQS/PQSPAR) / TX that the emulator silently ignores, with the reason / abort |
| `[T2DBG][H2 TXDONE]` / `[H2 TXQFULL]` | S3 | TX completion source: `ACK_OK`, `ACK_TXFAIL`, `TIMEOUT_500ms`, `CHIP1_INSTANT`, ignored late ACK; plus RTT |
| `[T2DBG][H3 TX]` / `[H3 ACK]` / `[H3 HB]` / `[H3 LINK]` | S3 | COBS `CAN_FRAME` to a C6 (flags, ticket, enqueue result) / `CAN_TX_ACK` round trip / heartbeat enqueue failure / first heartbeat per node |
| `[T2DBG][H4 RX]` / `[H4 READ]` / `[H4 IRQ]` | S3 | Incoming frame: `ACCEPT` / `REJ_BTR_MISMATCH` / `REJ_MODE` / `REJ_ACR_AMR` / `DEFER` / `OVERRUN` / CANdi released the RX buffer (= firmware read it) / CAN IRQ acknowledged |
| `[T2DBG][SUM H1/H2/H4/H3 ...]` | S3 | Counters every 5 s, including each C6's heartbeat stats and polled BUS_DIAG (TWAI state, TH8056 mode, TEC/REC, last RX ids) |
| `[C2DBG][H3 CANTX]` / `[C1DBG][H3 CANTX]` | C6 | C6 received the CAN_FRAME → TWAI result (why/err, µs) → ACK enqueue result |
| `[C2DBG][H3 HVWAKE]` | C6_2 | HV-wake pulse: M0/M1 during wake (expect 0/1), single-shot queued, drain time, `tx_failed` count, TEC/REC, or the abort reason |
| `[C?DBG][H3 STREAM]` / `[H3 FLASHSAFE]` | C6 | Raw-stream lease enabled / disabled / **LAPSED**, FLASH_SAFE transitions |
| `[C?DBG][SUM IBUS/PBUS]` / `[SUM LINK]` | C6 | Every 2 s: TWAI status (state, TEC/REC, bus_err, tx_failed, rx_missed), stream/flash-safe flags, forwarded frames, batch ok/fail, link CRC/seq/txQ drops, relayed count |
| `[C?DBG][H3 TWAI]` | C6 | Every TWAI state change (RUNNING/BUS_OFF/RECOVERING/STOPPED), every abandoned frame (`tx_failed`), and P-Bus REC crossing error-passive |
| `[C?DBG][H3 TXRESULT]` | C6 | ~300 ms (I-Bus) / ~100 ms (P-Bus) after each Tech 2 frame: whether it really got onto the wire (`ON WIRE OK` / `FAILED: went BUS-OFF` / `STILL PENDING`) |
| `[C?DBG][SUM PINS]` | C6 | Raw transceiver RxD/TxD pin activity (% low + edge count), plus TH8056 M0/M1 pin levels |

## What to send back

1. **Boot only (no Tech 2 key presses):** power all 3 boards, let the Tech 2 reach the splash, wait 20 s, type `regs` and `sum`. Send all 3 logs.
2. **Failing operation:** from power-on, go through the Tech 2 menus to the I-Bus module and then a P-Bus module (e.g. ECM) until it fails. Then type `regs` and `sum`. Send all 3 logs **plus** the exact Tech 2 menu path and the on-screen error text.
3. Say whether this is on the **bench** (what else is on each bus) or **in the car** (ignition state).
