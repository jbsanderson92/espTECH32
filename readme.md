# espTECH32 — Hardware Build Guide (ESP32-S3 + Dual ESP32-C6)

`espTECH32` is a standalone, wired automotive diagnostic and flashing interface built around an **ESP32-S3** host controller and **two ESP32-C6** CAN-bus modem nodes. Each CAN bus runs on its own dedicated C6 microcontroller and transceiver, communicating back to the S3 over high-speed hardware UART—no Bluetooth, no companion phone app, and no shared-bus contention.

## Architecture Overview

| Node | Role | Key Hardware |
|---|---|---|
| **ESP32-S3** | Host controller, UI / CLI, file storage | 16 MB Flash, 8 MB PSRAM, microSD slot (mandatory), optional display |
| **ESP32-C6 #1** | **I-Bus** modem (SWCAN — 33.333 / 83.333 kbps) | TH8056KDC (or compatible SWCAN transceiver) |
| **ESP32-C6 #2** | **P-Bus** modem (HS-CAN — 500 kbps) | SN65HVD230 (VP230) 3.3V CAN transceiver |

* **Headless support:** A display is optional for future CLI-only builds, but the **microSD card slot on the S3 is mandatory** for logging, security access, and SPS file storage.
* **Future expansion:** Splitting I-Bus and P-Bus across two C6 nodes leaves headroom to add a K-Bus / K-Line transceiver later for broader model-year support.

---

## Bill of Materials (BOM)

* **1× ESP32-S3** (16 MB Flash, 8 MB PSRAM) with microSD card slot *(and display, if not building headless)*
* **2× ESP32-C6** *(e.g., ESP32-C6 SuperMini or XIAO ESP32-C6)*
* **1× TH8056KDC** SWCAN transceiver *(or pin/function-compatible equivalent such as NCV7356)* — **I-Bus**
* **1× SN65HVD230 (VP230)** 3.3V CAN transceiver breakout — **P-Bus**
* **1× 12V-to-5V Buck Converter** *(automotive-rated, 2A–3A recommended)*
* **4× 180 Ω Resistors** *(inline series damping for 1 Mbps UART lines)*
* **1× OBD-II (J1962) Male Connector / Pigtail**
* **1× microSD Card** *(FAT32 formatted)*

---

## Power Distribution

All three microcontrollers run from a single shared 5V buck converter with a common ground reference.

1. **+12V Input (OBD-II Pin 16):**
   * Feeds the **12V-to-5V buck converter `VIN`**.
   * Feeds the **TH8056KDC `VBAT` pin** directly *(12V is required for SWCAN operation and High-Voltage Wake-Up)*.
2. **5V Rail (Buck Output):**
   * Wire in parallel to `5V` on the **ESP32-S3**, **ESP32-C6 #1**, and **ESP32-C6 #2**.
3. **3.3V Logic:**
   * Power the **VP230** from **ESP32-C6 #2's `3.3V` pin**.
   * If your **TH8056KDC** breakout uses an open-drain `RXD` output without an onboard pull-up, pull `RXD` up to **ESP32-C6 #1's `3.3V` rail** *(e.g., 4.7 kΩ–10 kΩ)*.
4. **Common Ground (Star GND):**
   * Tie **OBD-II Pins 4 & 5**, buck converter `GND`, all three ESP32 `GND` pins, and both transceiver `GND` pins together.

> **Warning:** Never connect 12V to any ESP32 pin or to the VP230. Only the buck converter input and the TH8056KDC `VBAT` pin receive 12V.

---

## Wiring & Pinouts

### 1. OBD-II (J1962) Connections

| OBD-II Pin | Vehicle Signal | Connect To |
|---|---|---|
| **Pin 1** | I-Bus (SWCAN) | TH8056KDC `CANH / SWCAN` |
| **Pin 4** | Chassis Ground | Common `GND` |
| **Pin 5** | Signal Ground | Common `GND` |
| **Pin 6** | P-Bus High (HS-CAN H) | VP230 `CANH` |
| **Pin 14** | P-Bus Low (HS-CAN L) | VP230 `CANL` |
| **Pin 16** | +12V Battery (VBAT) | Buck Converter `VIN` **and** TH8056KDC `VBAT` |

---

### 2. Inter-MCU UART Wiring (ESP32-S3 ↔ Dual ESP32-C6)

The ESP32-S3 uses two dedicated hardware UART peripherals (`UART1` for I-Bus, `UART2` for P-Bus) running at **1,000,000 baud (1 Mbps)**, leaving native USB / `UART0` free for flashing and CLI access.

Place a **180 Ω series resistor** inline on every `TX`/`RX` line and keep wire runs short (under ~10 in / 25 cm) to prevent ringing and dropped frames at 1 Mbps.

| Link | ESP32-S3 Pin | Inline Component | ESP32-C6 Pin |
|---|---|---|---|
| **I-Bus Modem (C6 #1)** | `UART1_TX` *(configurable)* | `180 Ω` resistor | C6 #1 `GPIO 4` (RX) |
| **I-Bus Modem (C6 #1)** | `UART1_RX` *(configurable)* | `180 Ω` resistor | C6 #1 `GPIO 5` (TX) |
| **P-Bus Modem (C6 #2)** | `UART2_TX` *(configurable)* | `180 Ω` resistor | C6 #2 `GPIO 4` (RX) |
| **P-Bus Modem (C6 #2)** | `UART2_RX` *(configurable)* | `180 Ω` resistor | C6 #2 `GPIO 5` (TX) |

*Note: S3 `UART1`/`UART2` GPIOs are freely remappable via the ESP32-S3 GPIO matrix—assign any free GPIOs that do not conflict with your board's microSD slot or display.*

---

### 3. ESP32-C6 #1 ↔ TH8056KDC (I-Bus / SWCAN)

| ESP32-C6 #1 Pin | TH8056KDC Pin | Notes |
|---|---|---|
| `TWAI_TX` *(configurable)* | `TXD` | CAN transmit |
| `TWAI_RX` *(configurable)* | `RXD` | CAN receive (3.3V logic) |
| `GPIO 23` | `MODE0` | Transceiver mode control |
| `GPIO 22` | `MODE1` | Transceiver mode control |
| `GND` | `GND` | Common ground |
| *(From OBD-II Pin 16)* | `VBAT` | +12V supply |
| *(To OBD-II Pin 1)* | `CANH / SWCAN` | Single-wire CAN bus |

#### TH8056KDC Mode Truth Table

Software-controlled `MODE0` / `MODE1` pins allow dynamic switching between standard 33.333 kbps operation and 83.333 kbps high-speed mode for flashing/SPS:

| `MODE0` (GPIO 23) | `MODE1` (GPIO 22) | Transceiver Mode |
|---|---|---|
| `LOW` (0) | `LOW` (0) | Sleep |
| `HIGH` (1) | `LOW` (0) | High-Speed (83.333 kbps) |
| `LOW` (0) | `HIGH` (1) | High-Voltage Wake-Up (HVWU) |
| `HIGH` (1) | `HIGH` (1) | Normal (33.333 kbps) |

---

### 4. ESP32-C6 #2 ↔ SN65HVD230 / VP230 (P-Bus / HS-CAN)

| ESP32-C6 #2 Pin | VP230 Pin | Notes |
|---|---|---|
| `TWAI_TX` *(configurable)* | `CTX` (TXD) | CAN transmit |
| `TWAI_RX` *(configurable)* | `CRX` (RXD) | CAN receive |
| `3.3V` | `3V3` | 3.3V supply |
| `GND` | `GND` | Common ground |
| *(To OBD-II Pin 6)* | `CANH` | High-speed CAN High (500 kbps) |
| *(To OBD-II Pin 14)* | `CANL` | High-speed CAN Low (500 kbps) |

#### P-Bus Termination Note
* **In-vehicle (OBD-II):** The car's P-Bus is already terminated with two 120 Ω resistors (~60 Ω total). **Remove the onboard 120 Ω resistor** from the VP230 breakout (or put it on a jumper) so the tool does not overload the bus.
* **Bench testing:** Keep a single 120 Ω terminator across `CANH` and `CANL` if testing against a standalone module with no bus termination.
* Ensure the VP230 slope-control pin (`Rs`) is tied to `GND` (standard on most breakouts) for full 500 kbps speed.

---

## Bring-Up & Verification Checklist

1. **Power check (unplugged from MCUs):** Feed 12V to the buck converter and confirm a clean **5.0V** output before wiring the ESP32 boards.
2. **Ground check:** Confirm continuity between OBD-II Pins 4/5, all three ESP32 `GND` pins, and both transceivers.
3. **UART link test:** Flash the S3 and both C6 nodes and verify clean **1 Mbps** communication between `S3 ↔ C6 #1` and `S3 ↔ C6 #2` before connecting to the vehicle.
4. **SD card check:** Verify the S3 mounts the FAT32 microSD card at boot.
5. **Bus check:**
   * Confirm **P-Bus** reads valid 500 kbps frames on OBD-II Pins 6 & 14.
   * Confirm **I-Bus** reads valid 33.333 kbps frames on OBD-II Pin 1 with `MODE0 = HIGH` and `MODE1 = HIGH`.