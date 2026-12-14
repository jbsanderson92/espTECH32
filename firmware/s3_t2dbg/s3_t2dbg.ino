// =============================================================================
// debug_tech2_can / s3_t2dbg
// -----------------------------------------------------------------------------
// Isolated S3 debug build that boots DIRECTLY into ESP32 Tech 2 + embedded CANdi
// mode (no ICM2 UI, no NVS one-shot flag, no SD logger, no USB SLCAN).
//
// It mirrors exactly the Tech 2 branch of firmware/s3_master/s3_master.ino setup():
//   initSharedState -> SPI2 CS deselect -> SPI.begin -> g_displayHw.init()
//   -> COBS UART1 bridge (UART_BRIDGE_BAUD) -> IcmRouter(S3) -> tech2ModeSetup()
//
// All CAN bridge instrumentation lives in this folder's copy of tech2_mode.cpp
// (search for "T2DBG"). See ../../README.md for log tags and serial commands.
// =============================================================================
#include <Arduino.h>
#include <SPI.h>

#include "../../user_config.h"
#include "../../shared_protocol.h"
#include "../common/icm_link.h"
#include "shared_state.h"
#include "display_hw.h"
#include "tech2_mode.h"

void initSharedState(); // defined in shared_state.cpp

namespace {
IcmLinkPort g_c6Port;
IcmRouter   g_router;
} // namespace

void setup() {
    digitalWrite(PIN_S3_UART_TX, HIGH);
    pinMode(PIN_S3_UART_TX, OUTPUT);
    pinMode(PIN_S3_UART_RX, INPUT_PULLUP);
    Serial1.setRxBufferSize(8192);
    Serial1.setTxBufferSize(4096);

    Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
    Serial.setTxTimeoutMs(0);
#endif
    delay(1500); // Give the USB-CDC host time to attach so boot logs are not lost
    Serial.println("\n[T2DBG] ===== debug_tech2_can S3 build: direct Tech 2 + CANdi boot =====");
    Serial.printf("[T2DBG] UART_BRIDGE_BAUD=%lu  Serial1 RX=%d TX=%d\n",
                  static_cast<unsigned long>(UART_BRIDGE_BAUD), PIN_S3_UART_RX, PIN_S3_UART_TX);

    initSharedState();
    pinMode(PIN_LCD_CS, OUTPUT);
    digitalWrite(PIN_LCD_CS, HIGH);
    pinMode(PIN_SD_CS, OUTPUT);
    digitalWrite(PIN_SD_CS, HIGH);
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SD_CS);
    g_displayHw.init();
    g_c6Port.begin(&Serial1, PIN_S3_UART_RX, PIN_S3_UART_TX, UART_BRIDGE_BAUD, 8192, 4096);
    g_router.init(ICM_NODE_S3_MASTER, &g_c6Port, nullptr);
    tech2ModeSetup(&g_c6Port, &g_router);
}

void loop() {
    tech2ModeLoop();
}
