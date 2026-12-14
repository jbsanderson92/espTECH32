#ifndef SAAB_ICM2_USER_CONFIG_H
#define SAAB_ICM2_USER_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

// =============================================================================
// INTER-MCU COBS UART DAISY-CHAIN BAUD RATE (SINGLE SOURCE OF TRUTH: S3 <-> C6_2 <-> C6_1)
// =============================================================================
// =============================================================================
#define UART_BRIDGE_BAUD             1000000UL
#define ICM_UART_BAUD                UART_BRIDGE_BAUD
// =============================================================================
// 0. VEHICLE IDENTITY, MARRIAGE CREDENTIALS & HARDWARE CLARIFICATION (EDITABLE)
// =============================================================================
// HARDWARE CLARIFICATION (NO AUDIO PASSTHROUGH / NO PHYSICAL MOST HARDWARE):
//   This build has NO physical audio passthrough and NO physical MOST/O-Bus
//   optical hardware. Virtual O-Bus (0x251..0x25A -> 0x651..0x65A / 0x551..0x55A)
//   is strictly software-emulated in the background to keep the car and Trionic 8
//   ECU happy with zero DTCs.

// Pre-populated vehicle VIN & immobilizer/marriage credentials (from ./KEEYSEED.csv & ./IMMOCIPH.txt)
// Future builders can edit these defines for their own vehicle.
#define USER_VEHICLE_VIN             "YS3FD49Y261121378"
#define ICM2_DEFAULT_MARRIED         0       // 0=Virginized ICM2 out-of-the-box (marry via Tech 2 in DEBUG: OFF)
#define ICM2_AUTO_MARRY_ON_FIRST_040 0       // 0=Require Tech 2 / CIM 0x040 b0==0x03 marriage sequence; 1=Auto-latch first 0x040
#define ICM2_MARRIAGE_SECRET         0x0000U // Editable 16-bit BE Vehicle Secret (0x040 b2:b3)
#define ICM2_MARRIAGE_RESPONSE       0x0000U // Editable 16-bit BE ICM2 Response (0x045 b2:b3; 0=derive from cipher)

// Editable Immobilizer Key / Cipher Block (extracted verbatim from ./IMMOCIPH.txt)
#define IMMO_KEY_12B                 0x1E, 0x72, 0xBD, 0x56, 0x4B, 0xFC, 0x0D, 0x06, 0x77, 0x92, 0x7B, 0x39
#define IMMO_MANUFACTURER_TAG        0x4F, 0x50, 0x45, 0x4C /* "OPEL" */
#define IMMO_INIT_STATE_4B           0x51, 0x0E, 0x24, 0x20
#define IMMO_RESP_PREFIX_4B          0x07, 0x66, 0x42, 0x00 // Observed 0x488 b0..b3 prefix in KEEYSEED.csv

// =============================================================================
// 1. OPTIONAL HARDWARE PINS (COMMENTED OUT FOR FUTURE 1:1 BUILDERS)
//    Missing stock dash hardware and O-Bus speaker/chime outputs are emulated
//    in software by default. Uncomment and assign GPIOs if wiring physical OEM
//    switches, OEM SIDC (737) harness signals, or an external chime speaker.
// =============================================================================

// --- Optional Physical Dash Buttons on ESP32-S3 (active-LOW to GND w/ pull-up) ---
// #define PIN_OPT_BTN_ESP_OFF       1   // Momentary dash ESP/TCS OFF switch -> I-Bus 0x310 b1[0]
// #define PIN_OPT_BTN_NIGHT_PANEL   2   // Night Panel toggle button         -> I-Bus 0x460 b0[6]
// #define PIN_OPT_BTN_CLEAR         38  // SID CLEAR / 3s Service Reset hold -> I-Bus 0x310 b0[0]
// #define PIN_OPT_BTN_CUSTOM_MENU   39  // Vehicle Customizations / SETTINGS menu trigger
// #define PIN_OPT_BTN_MORE          40  // Auxiliary / MORE menu softkey

// --- Optional OEM SIDC (737) Harness Inputs (ICM2 20-Pin Connector Pins 11-17) ---
// Exact Node 1 (P-Bus/HPD C6) GPIOs from ./p-bus/p-bus.ino, plus optional S3 ADC/buttons.
// NOTE: ICM2 Pins 14 & 15 swing 0V-5V at 960 Hz; scale to 3.3V (e.g. 2.5k / 5k divider)!
// #define PIN_OPT_C6_1_ILLUM_PWM     2   // Node 1 (P-Bus/HPD C6): ICM2 Pin 15 / SIDC Pin 5 960 Hz rheostat PWM (5V->3.3V divider)
// #define PIN_OPT_C6_1_STARTER_RELAY 3   // Node 1 (P-Bus/HPD C6): Optional active-HIGH starter relay output (forced LOW at boot).
                                     // PUSH START drives BOTH PIN_OPT_C6_1_STARTER_RELAY (when uncommented) AND P-Bus 0x140/0x488 crank when PUSH_START_PBUS_CRANK_ENABLE == 1.
// #define PIN_OPT_C6_1_SIDC_ENC_A    6   // Node 1 (P-Bus/HPD C6): ICM2 Pin 11 / SIDC Pin 1 INFO rotary quadrature A (INPUT_PULLUP)
// #define PIN_OPT_C6_1_SIDC_ENC_B    7   // Node 1 (P-Bus/HPD C6): ICM2 Pin 12 / SIDC Pin 2 INFO rotary quadrature B (INPUT_PULLUP)
// #define PIN_OPT_C6_1_SIDC_BTN_PWM  18  // Node 1 (P-Bus/HPD C6): ICM2 Pin 14 / SIDC Pin 4 960 Hz button ladder PWM (5V->3.3V divider)
// #define PIN_OPT_C6_1_HPD_WAKE      19  // Node 1 (P-Bus/HPD C6): Optional +5V SID Wake gate (ICM2 Pin 9)
// #define PIN_OPT_AMBIENT_LIGHT_ADC  3   // S3: Dash phototransistor ADC input -> I-Bus 0x460 b3
// #define BATT_VOLT_ADC_PIN         1   // S3: Optional battery voltage divider ADC fallback (disabled by default; primary is I-Bus 0x060)
#define BATT_VOLT_ADC_SCALE          5.70f // Divider ratio (e.g. 47k / 10k) when BATT_VOLT_ADC_PIN is enabled

// --- Optional O-Bus Chime / Turn-Signal Speaker & SWCAN HVWU on Node 2 (I-Bus/RTC C6) ---
#define ENABLE_CHIME_SPEAKER         0   // Set to 1 if external speaker/amp is wired on Node 2 (I-Bus/RTC C6)
// #define PIN_CHIME_OUT             7   // Node 2 (I-Bus/RTC C6): PWM / class-D amp output for 0x211 clicks & 0x490/0x500 chimes
// TH8056 mode pins are mapped unconditionally under Node 2 (ESP32-C6) below.

// =============================================================================
// 2. DISPLAY, BEZEL CROP & UI FEATURE TUNABLES (ESP32-S3)
// =============================================================================
#define TOP_CROP_PIXELS              15  // Top deadzone/bezel hide kept pitch black (default 15 px; adjustable to 14, 13, or 0)
#ifndef BOTTOM_NAV_BTN_W
#define BOTTOM_NAV_BTN_W             76  // Bottom [<] / [>] button width in pixels (valid 56..140; default 76 px)
#endif
#ifndef BOTTOM_NAV_BTN_H
#define BOTTOM_NAV_BTN_H             73  // Bottom [<] / [>] button height in pixels (valid 48..96; default 73 px = +10 px)
#endif

#define ICM_LCD_NATIVE_W             320
#define ICM_LCD_NATIVE_H             480
#define ICM_LCD_ROTATION             3   // Landscape 480x320
#define ICM_LCD_WIDTH                480
#define ICM_LCD_HEIGHT               320
#define ICM_DMA_STRIP_ROWS           32       // 480x32x2 = 30,720 B <= 32 KB ESP32-S3 single-burst SPI GDMA limit
#define LCD_SPI_WRITE_FREQ           80000000UL // 80 MHz max ST7796 SPI2 write clock on native ESP32-S3 FSPI IOMUX pins 11/12/13 (drop to 60000000UL or 40000000UL if long panel wiring shows SPI artifacts on GPIO-matrix pins; note ESP32-S3 divides 80 MHz PLL by integer N so <80 MHz runs at 40 MHz)
#define ICM_SPI_WRITE_HZ             LCD_SPI_WRITE_FREQ
#define ICM_SPI_READ_HZ              16000000UL
#define ICM_SD_SPI_HZ                20000000UL
#define ICM_SD_FALLBACK_HZ           12000000UL
#define ICM_BL_PWM_HZ                44100UL
#define ICM_BL_PWM_CH                7
#define ICM_TOUCH_I2C_ADDR           0x38
#define ICM_TOUCH_I2C_HZ             400000UL // 400 kHz Fast Mode I2C for FT5x06/FT6336U

#define UI_USE_FAHRENHEIT            1
#define UI_USE_IMPERIAL_MPG          1
#define COOLANT_WARN_F               240    // 115.6 C Over-Temp Guard trip threshold (read-only P-Bus)
#define COOLANT_CLEAR_F              238    // hysteresis auto-clear threshold
#define IAT_WARN_F                   165    // 73.9 C optional read-only P-Bus IAT trip threshold
#define IAT_CLEAR_F                  155    // 68.3 C IAT hysteresis auto-clear threshold
#define BOOST_PULL_START_PSI         1.5f   // Crossing >= 1.5 PSI starts a new auto-resetting acceleration pull peak
#define BOOST_PULL_END_PSI           0.5f   // Dropping <= 0.5 PSI starts shift-debounce timer
#define BOOST_PULL_HOLD_MS           1500UL // Shift-debounce (1.5 s) before latching pull's peak PSI
#define ICM_BL_NIGHT_MIN             28U    // Minimum nighttime IPS backlight PWM floor for Auto-Dim Sync (0..255)
#define ICM_BL_RAMP_STEP             10U    // Smooth backlight PWM ramp step per 33 ms UI frame
#define ICM_SCREEN_WAKE_MS           6000UL   // Temporary touch wake duration when blanked by Night Panel / Reverse
#define ICM_TOUCH_WAKE_GRACE_MS      300UL    // Post-release (touchCount==0) settle lockout after waking a blanked screen
#define ICM_STANDBY_WAKE_MS          15000UL  // Temporary touch/button wake window during 0x060==00 00 standby
#define ICM_IDLE_SLEEP_MS            300000UL // 5-minute key-off idle backlight sleep timeout when Passthrough is OFF
#define ENABLE_AUTO_DIM_SYNC_DEF     1      // Auto-Dim Sync default ON
#define ENABLE_OVERTEMP_GUARD_DEF    1      // 240 F Over-Temp Guard default ON
#define ENABLE_NIGHT_SCR_OFF_DEF     0      // Night Panel Screen Off default OFF
#define ENABLE_REV_SCR_OFF_DEF       0      // Reverse Screen Off default OFF
// Milestone 3 SPECIAL menu defaults (all OFF on first boot; persisted in S3 NVS & synced to C6_2/C6_1)
#define ENABLE_COMFORT_BLINKERS      0   // 3-flash comfort turn signal on <550 ms stalk tap (operational 0x211)
#define ENABLE_AUTO_COMFORT_FOGS     0   // Legacy alias (superseded by EXTRA blinkers submenu below)
#define ENABLE_EXTRA_BLINK_MASTER    0   // Master enable for EXTRA blinkers locked 1:1 to stock 0x211 flash
#define ENABLE_EXTRA_BLINK_FRONT_FOG 0   // Extra blinker: Front Fog Lights (0x300 b0[3])
#define ENABLE_EXTRA_BLINK_REAR_FOG  0   // Extra blinker: Rear Fog Lights (0x300 b0[4])
#define ENABLE_EXTRA_BLINK_REAR_BRAKE 0  // Extra blinker: Rear Brake Lights (0x091 b1[7])
#define ENABLE_EXTRA_BLINK_REAR_REVERSE 0 // Extra blinker: Rear Reverse Lights (0x370 b0[3])
#define ENABLE_CHMSL_3BLINK          0   // HIGH MIDDLE 3 BLINK: 3x 110 ms pulse-then-solid on brake apply (0x091 b1[7])
#define ENABLE_PUSH_START            0   // Full-screen LAUNCH/START touch button when Key==ON & RPM==0

// Milestone 3 lighting & Push Start safety tunables
#define COMFORT_TAP_MAX_MS           550UL  // Max stalk hold duration to arm 3-blink comfort extension
#define COMFORT_TARGET_BLINKS        3U     // Total blink cycles (stock BCM + comfort extension)
#define CHMSL_3BLINK_PULSE_MS        110UL  // ~100-120 ms on/off pulse half-period (3 pulses = 660 ms)
#define CHMSL_REARM_OFF_BRAKE_MS     6000UL // Stop-and-go cooldown: ~6 s continuously off brake to re-arm
#define CHMSL_REARM_SPEED_KPH10      80U    // Or vehicle speed > 5 mph (8.0 km/h = 80 in 0.1 km/h units)

// PUSH START starter actuation & hard safety interlocks (enforced on BOTH S3 and C6_1)
// Note: Stock-harness P-Bus cranking asserts 0x140 crank request (with valid rolling checksum) and
// refreshes T8 0x488 immobilizer response; PIN_OPT_C6_1_STARTER_RELAY (GPIO 3) also drives if enabled.
#define PUSH_START_PBUS_CRANK_ENABLE 1      // 1=Assert P-Bus 0x140 crank request + 0x488 immo refresh; 0=GPIO relay only
#define PUSH_START_140_CRANK_MASK    0x04U  // P-Bus 0x140 b1 crank request bit (0x03 -> 0x07 during crank)
#define PUSH_START_RPM_CUTOFF        300U   // Immediately stop cranking the instant 0x110 RPM > 300
#define PUSH_START_MAX_CRANK_MS      4000UL // Hard 4.0-second maximum continuous crank timeout
#define PUSH_START_COOLDOWN_MS       3000UL // Mandatory cooldown after 4.0s timeout / RPM > 300 cutoff
#define PUSH_START_CMD_PERIOD_MS     80UL   // S3 -> C6_1 crank hold-alive TX interval
#define PUSH_START_CMD_TTL_MS        240UL  // C6_1 watchdog release timeout if hold-alive stops

// =============================================================================
// 3. VERIFIED 3-MCU HARDWARE PINOUTS
// =============================================================================

// --- Master: ESP32-S3 (3.5" ST7796 IPS + FT5x06/FT6336U + microSD + 2 Buttons) ---
// Extracted from ./display/display/display.ino
#ifdef __cplusplus
constexpr int PIN_BTN_LEFT  = 6;  // BACK (<)
constexpr int PIN_BTN_RIGHT = 21; // ENTER / FORWARD (>)
#else
#define PIN_BTN_LEFT   6
#define PIN_BTN_RIGHT  21
#endif

#define PIN_LCD_CS                   10
#define PIN_LCD_RST                  14
#define PIN_LCD_DC                   9
#define PIN_SPI_MOSI                 11
#define PIN_SPI_SCK                  12
#define PIN_SPI_MISO                 13
#define PIN_LCD_BL                   8
#define PIN_SD_CS                    7   // Shares SPI2 (11/12/13) with ST7796

#define PIN_CTP_SCL                  18
#define PIN_CTP_RST                  16
#define PIN_CTP_SDA                  17
#define PIN_CTP_INT                  15

// S3 <-> Node 2 (I-Bus/RTC C6) UART1 via 390 ohm inline resistors
#define PIN_S3_UART_RX               4   // <- 390R <- Node 2 GPIO 3 (TX)
#define PIN_S3_UART_TX               5   // -> 390R -> Node 2 GPIO 2 (RX)

// --- Node 1: ESP32-C6 (2x VP230: Ch A = SID-HPD 115.2k UART, Ch B = 500k P-Bus TWAI) ---
// Extracted verbatim from ./p-bus/p-bus.ino
#define PIN_C6_1_PBUS_TX             0   // VP230 Ch B TxD (500 kbps P-Bus TWAI0; drive HIGH before twai_driver_install)
#define PIN_C6_1_PBUS_RX             1   // VP230 Ch B RxD (500 kbps P-Bus TWAI0)
#define PIN_C6_1_HPD_TX              4   // VP230 Ch A TxD (115200 bps SID-HPD UART1; drive HIGH at boot)
#define PIN_C6_1_HPD_RX              5   // VP230 Ch A RxD (115200 bps SID-HPD UART1; half-duplex echo drain)
#define PIN_C6_1_LINK_TX             16  // -> 680R/1k -> Node 2 GPIO 17 [UART0 TX]
#define PIN_C6_1_LINK_RX             17  // <- 680R/1k <- Node 2 GPIO 16 [UART0 RX]
#define PIN_C6_1_HB_LED              15  // Onboard heartbeat LED (free; does not collide with 0..7 or 16..18)
// Optional second UART if physical wiring is changed to S3 <-> Node 1 <-> Node 2:
// #define PIN_C6_1_ALT_S3_RX        19
// #define PIN_C6_1_ALT_S3_TX        20

// --- Node 2: ESP32-C6 (DS1339 I2C RTC + TH8056KDC 33.333 kbps I-Bus) ---
// Extracted verbatim from ./i-bus/i-bus.ino
#define PIN_C6_2_S3_RX               2   // <- 390R <- ESP32-S3 GPIO 5 (TX) [UART1 RX]
#define PIN_C6_2_S3_TX               3   // -> 390R -> ESP32-S3 GPIO 4 (RX) [UART1 TX]
#define PIN_C6_2_IBUS_TX             4   // TH8056KDC Pin 1 (TxD) [TWAI0 TX]
#define PIN_C6_2_IBUS_RX             5   // TH8056KDC Pin 4 (RxD + 2.2k pull-up to 3.3V) [TWAI0 RX]
#define TH8056_MODE0_PIN             23  // TH8056 MODE0 (0/0=Sleep, 0/1=HVWU, 1/1=Normal)
#define TH8056_MODE1_PIN             22  // TH8056 MODE1
#define PIN_IBUS_TH8056_MODE0        TH8056_MODE0_PIN
#define PIN_IBUS_TH8056_MODE1        TH8056_MODE1_PIN
#define PIN_C6_2_HB_LED              15  // Onboard heartbeat LED
#define PIN_C6_2_LINK_TX             16  // -> 680R/1k -> Node 1 GPIO 17 [UART0 TX]
#define PIN_C6_2_LINK_RX             17  // <- 680R/1k <- Node 1 GPIO 16 [UART0 RX]
#define PIN_C6_2_RTC_SQW             18  // DS1339 SQW/INT (optional)
#define PIN_C6_2_RTC_SCL             19  // DS1339 SCL (5.6k pull-up)
#define PIN_C6_2_RTC_SDA             20  // DS1339 SDA (5.6k pull-up)
#define DS1339_I2C_ADDR              0x68
#define DS1339_FORCE_TRICKLE_OFF     1   // Keep REG_TRICKLE=0x00 for non-rechargeable CR2032
#define BCM_RTC_SETTLE_MS            3500UL // Wait 3.5s after killswitch power-up / bus wake before writing BCM 0x670
#define BCM_RTC_RETRY_MS             2000UL // Closed-loop retry interval until BCM 0x520 matches DS1339

// =============================================================================
// 4. UART BACKBONE, CAN TIMING & S3 PSRAM RING-BUFFER TUNABLES
// =============================================================================
// Inter-MCU COBS UART link baud rate (UART_BRIDGE_BAUD / ICM_UART_BAUD) is defined at the top of user_config.h.
#define SID_HPD_BAUD                 115200UL // Half-duplex differential UART over VP230
#define SID_HPD_BRT_GREEN_MAX        0x79U    // Car-verified 384x64 green panel max brightness (0x18..0x79)
#define SID_HPD_BRT_ORANGE_MAX       0x79U    // Car-verified 64x64 amber icon zone max brightness
#define SID_HPD_USE_RAW_TILES        0        // 0=stock 0x10/0x11/0x30/0x33 HPD objects + mirror FB; 1=raw 0x32 64x8 tiles
#define SID_HPD_KEEPALIVE_MS         10000UL  // Periodic 0x81 link keepalive while awake
#define SID_DEFAULT_PAGE             0U       // 0=D.T.E.+MPG, 1=Fuel Avg, 2=Avg Speed, 3=Speed W, 4=Dist, 5=Date
#define SID_SPEED_WARN_MPH_DEF       75U      // Default speed warning threshold (mph)
#define PBUS_CAN_BPS                 500000UL // ISO 11898 High-Speed CAN
#define IBUS_CAN_BPS                 33333UL  // GMLAN SWCAN (TWAI BRP=60, TSEG1=15, TSEG2=4, SJW=3 @ 40 MHz)

#define PSRAM_PBUS_RING_BYTES        (2UL * 1024UL * 1024UL) // 2 MB PSRAM SPSC ring buffer on S3 Core 0
#define PSRAM_IBUS_RING_BYTES        (512UL * 1024UL)        // 512 KB PSRAM SPSC ring buffer on S3 Core 0
#define SD_SYNC_INTERVAL_MS          500UL                   // Kill-switch safe FAT32 sync interval
#define SD_ROTATE_MAX_BYTES          (50UL * 1024UL * 1024UL)

// =============================================================================
// 5. VIRTUAL O-BUS SPOOFING, ICM2 MARRIAGE & IMMOBILIZER CIPHER KEYS
// =============================================================================

// Virtual O-Bus (MOST25) health spoofing & default car-safe DEBUG bus startup
// NOTE: Strictly software-emulated in background for 0 DTCs; NO physical MOST or audio HW.
#define ENABLE_VIRTUAL_OBUS          1
#define VIRTUAL_OBUS_NODE_MASK       0x00FFU // Bits 0..7: EHU, CDF, AMP1, AMP2, CDCR, DVD, CU, DAB (0x03FF max)
#define DEFAULT_DEBUG_BUS_MODE       1       // 0=OFF (1:1 Virginized/Tech2 ICM2 + Full O-Bus), 1=ON - Passive (DEFAULT), 2=ON - ESP Button, 3=ON - FAKE
#define DEFAULT_BUS_TX_FLAGS         0x00U   // Matches DEFAULT_DEBUG_BUS_MODE=1 (ON - Passive): all ICM2/O-Bus TX flags OFF by default

// P-Bus Trionic 8 Immobilizer Challenge/Response (0x480 -> 0x488)
// IMPORTANT: Keep 0 when stock CIM is installed (passive verify + /logs/Keyseed logging only).
// Set to 1 only for CIM-less bench/standalone T8 cranking tests to avoid 0x488 bus collision.
#define ENABLE_PBUS_IMMO_RESPONDER   0

static const uint8_t T8_BITMASK[9] = {
    0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80
};

static const uint8_t T8_KEY_SCHED[29] = {
    IMMO_KEY_12B,
    IMMO_MANUFACTURER_TAG,
    IMMO_KEY_12B, 0x4F
};

static const uint8_t T8_INIT_STATE[4] = { IMMO_INIT_STATE_4B };

static const uint8_t T8_SBOX[256] = {
    0xA8,0xA1,0x45,0xBA,0x5E,0xF7,0xBA,0x01,0x4E,0x47,0x03,0x18,0xF5,0xB8,0x11,0x4E,
    0x13,0x5E,0xBA,0xE5,0x45,0xA8,0x4C,0xF7,0xF5,0xB8,0xFC,0x03,0xAA,0x47,0xE7,0x18,
    0x5F,0x00,0xF6,0x1B,0xED,0x12,0x09,0xE4,0xB9,0xE6,0xF4,0xB9,0x02,0x19,0xA2,0xEF,
    0xA0,0xBB,0x4D,0x44,0xB2,0x4D,0xBB,0x56,0x46,0x5D,0x0B,0xA2,0x5D,0xA2,0x54,0xFD,
    0x45,0x4C,0xBA,0xE5,0xB3,0xBA,0x45,0x5E,0xAA,0xA3,0xF5,0x4E,0x18,0x55,0xEE,0x11,
    0xEC,0x13,0x57,0x08,0xBA,0x45,0xA1,0x1A,0x0A,0xF5,0x11,0xEE,0xF5,0xAA,0x0A,0xF5,
    0xA0,0xFF,0x09,0x56,0x12,0x4D,0xF6,0xA9,0x4F,0x10,0x02,0xFD,0xFD,0xE6,0x5D,0xA2,
    0x5F,0xE4,0xB2,0xBB,0x4D,0xB2,0x44,0xA9,0xB9,0x02,0xF4,0x5D,0x02,0x5D,0xAB,0x02,
    0x73,0x7A,0x8C,0x61,0x8C,0x25,0x73,0xDA,0x95,0x9C,0xCA,0xC3,0x27,0x6A,0xD8,0x95,
    0xC8,0x85,0x61,0x3E,0x9E,0x73,0x97,0x2C,0x2E,0x63,0x27,0xD8,0x71,0x9C,0x3C,0xC3,
    0x96,0xDB,0x2D,0xD2,0x2D,0xC0,0xD2,0x2D,0x70,0x3D,0x2F,0x70,0xC2,0xCB,0x79,0x26,
    0x69,0x72,0x96,0x8D,0x7B,0x84,0x60,0x9F,0x8F,0x94,0xD0,0x6B,0x94,0x6B,0x8F,0x34,
    0x8C,0x97,0x73,0x2C,0x73,0x68,0x8C,0x97,0x63,0x78,0x3C,0x87,0xD8,0x87,0x27,0xD8,
    0x3E,0xC1,0x9E,0xC1,0x61,0x9E,0x61,0xDA,0xD1,0x2E,0xD1,0x2E,0x2E,0x71,0xCA,0x35,
    0x7B,0x24,0xC0,0x9F,0xC0,0x9F,0x3F,0x60,0x94,0xCB,0xCB,0x34,0x2F,0x34,0x94,0x6B,
    0x9F,0x36,0x69,0x60,0x84,0x69,0x96,0x7B,0x70,0xD9,0x26,0x8F,0xCB,0x86,0x79,0xD0
};

// =============================================================================
// 6. TRIONIC 8 CARD-7 ("TRIONIC") LIVE TUNING RAM POLLING (0x7E0 / 0x7E8)
//    C6_1 enforces 100% passive P-Bus listen-only (ZERO 0x7E0 TX) on Cards 1-6
//    and ALL submenus. Polling runs ONLY when Main Menu Card 7 is visible,
//    screen is awake, Passthrough is OFF, and goCAN DTC scan is idle.
// =============================================================================
#define T8_POLL_INTERVAL_MS          150UL        // 6.67 Hz rate cap (strictly 5-8 Hz)
#define T8_POLL_REPLY_TIMEOUT_MS     90UL         // Non-blocking ISO-TP / OBD single-request timeout
#define T8_POLL_ERR_STREAK_THRESH    4U           // Consecutive timeouts before rate-limited T8 POLL ERR toast

// Paste your 24-bit T8Suite SRAM symbol addresses (0x10xxxx) below.
// Default 0x00000000UL = safe unconfigured mode:
//   - IGN falls back cleanly to read-only OBD Mode 0x01 PID 0x0E (Timing Advance)
//   - Knock & Misfire display "CFG ADDR" with zero unverified SRAM queries.
#define T8_ADDR_IGNPROT_FIOFFSET     0x00000000UL // IgnProt.fi_Offset (int16_t BE, 2 bytes, 0.1 deg/LSB)
#define T8_SIZE_IGNPROT_FIOFFSET     2U
#define T8_SIGNED_IGNPROT_FIOFFSET   1
#define T8_SCALE_IGNPROT_FIOFFSET    0.1f

#define T8_ADDR_KNKDET_CNT           0x00000000UL // KnkDet.Cnt[4] (4x uint16_t BE = 8 bytes, Cyl 1..4)
#define T8_SIZE_KNKDET_CNT           8U
#define T8_ELEM_BYTES_KNKDET_CNT     2U           // 2 = 4x uint16_t BE (8B); set 1 if 4x uint8_t (4B)

#define T8_ADDR_MISSF_CNT            0x00000000UL // Missf.Cnt[4] (4x uint16_t BE = 8 bytes, Cyl 1..4)
#define T8_SIZE_MISSF_CNT            8U
#define T8_ELEM_BYTES_MISSF_CNT      2U           // 2 = 4x uint16_t BE (8B); set 1 if 4x uint8_t (4B)

#endif // SAAB_ICM2_USER_CONFIG_H
