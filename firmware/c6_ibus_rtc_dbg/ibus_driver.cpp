#include "ibus_driver.h"
#include <string.h>
#include "driver/gpio.h" // C2DBG: raw RX/TX pin sampling

// C2DBG: debug_tech2_can instrumentation -> USB-CDC Serial on C6_2
#if ARDUINO_USB_CDC_ON_BOOT
#define C2DBG(...) Serial.printf(__VA_ARGS__)
#else
#define C2DBG(...) do {} while (0)
#endif

namespace {
// C2DBG: TWAI state names (twai_state_t: 0=STOPPED 1=RUNNING 2=BUS_OFF 3=RECOVERING)
const char* c2dbgStateName(uint32_t s) {
    static const char* const k[] = { "STOPPED", "RUNNING", "BUS_OFF", "RECOVERING" };
    return (s < 4U) ? k[s] : "UNINIT";
}
// C2DBG: sample a GPIO for windowUs, report % of samples LOW and number of level changes
void c2dbgSamplePin(int pin, uint32_t windowUs, uint32_t& lowPct, uint32_t& edges) {
    uint32_t n = 0U, lows = 0U;
    edges = 0U;
    int prev = gpio_get_level(static_cast<gpio_num_t>(pin));
    const uint32_t t0 = micros();
    while ((micros() - t0) < windowUs) {
        const int lv = gpio_get_level(static_cast<gpio_num_t>(pin));
        if (lv == 0) lows++;
        if (lv != prev) { edges++; prev = lv; }
        n++;
    }
    lowPct = n ? (lows * 100U) / n : 0U;
}
} // namespace

namespace {
constexpr uint16_t kCcWatchIds[20] = {
    0x060U, 0x070U, 0x090U, 0x091U, 0x108U, 0x140U, 0x160U, 0x170U, 0x183U, 0x210U,
    0x230U, 0x300U, 0x370U, 0x380U, 0x390U, 0x440U, 0x480U, 0x490U, 0x530U, 0x532U
};

int ccWatchIndex(uint16_t id) {
    for (size_t i = 0; i < 20U; i++) {
        if (kCcWatchIds[i] == id) return static_cast<int>(i);
    }
    return -1;
}
} // namespace

bool IBusDriver::installTwaiDriver(bool listenOnly) {
    digitalWrite(PIN_C6_2_IBUS_TX, HIGH);
    pinMode(PIN_C6_2_IBUS_TX, OUTPUT);
    pinMode(PIN_C6_2_IBUS_RX, INPUT_PULLUP);

    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(
        static_cast<gpio_num_t>(PIN_C6_2_IBUS_TX),
        static_cast<gpio_num_t>(PIN_C6_2_IBUS_RX),
        listenOnly ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
    g.rx_queue_len = 256;
    g.tx_queue_len = 32;

    // 40 MHz XTAL / (60 * (1 + 15 + 4)) = 33,333.33 bps (Saab 9-3 GMLAN SWCAN, 80% sample point)
    twai_timing_config_t t = TWAI_TIMING_CONFIG_50KBITS();
#if SOC_TWAI_CLK_SUPPORT_XTAL
    t.clk_src              = TWAI_CLK_SRC_XTAL;
#else
    t.clk_src              = TWAI_CLK_SRC_DEFAULT;
#endif
    t.quanta_resolution_hz = 0;
    t.brp                  = 60;
    t.prop_seg             = 0;
    t.tseg_1               = 15;
    t.tseg_2               = 4;
    t.sjw                  = 3;
    t.ssp_offset           = 0;
    t.triple_sampling      = false;

    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (twai_driver_install(&g, &t, &f) != ESP_OK) {
        twaiReady_  = false;
        listenOnly_ = listenOnly;
        return false;
    }
    twaiReady_  = (twai_start() == ESP_OK);
    listenOnly_ = listenOnly;
    busOff_     = false;
    twaiState_  = twaiReady_ ? static_cast<uint8_t>(TWAI_STATE_RUNNING) : 0xFFU;
    return twaiReady_;
}

bool IBusDriver::begin(IcmRouter* router, bool listenOnly, bool allowHvWake) {
    router_           = router;
    listenOnly_       = listenOnly;
    allowHvWake_      = allowHvWake;
    rawStreamEnabled_ = false;
    rawStreamLeaseMs_ = 0;
    batch_.bus_id     = ICM_BUS_IBUS;
    batch_.count      = 0;
    twaiState_        = 0xFFU;
    twaiBusErr_       = 0U;
    lastWakePulseMs_  = 0U;
    for (uint8_t i = 0; i < 4U; i++) {
        lastRxIds_[i] = 0xFFFFU;
    }
    memset(ccShadowData_, 0, sizeof(ccShadowData_));
    memset(ccShadowDlc_, 0, sizeof(ccShadowDlc_));
    memset(ccShadowValid_, 0, sizeof(ccShadowValid_));

    pinMode(TH8056_MODE0_PIN, OUTPUT);
    pinMode(TH8056_MODE1_PIN, OUTPUT);
    setTransceiverMode(TH8056_MODE_NORMAL);

    const bool ok = installTwaiDriver(listenOnly_);
    if (ok && !listenOnly_ && allowHvWake_) {
        sendWakePulse0x100();
    }
    return ok;
}

void IBusDriver::setListenOnly(bool listenOnly) {
    if (twaiReady_ && listenOnly == listenOnly_) {
        return;
    }
    if (twaiReady_) {
        twai_stop();
        twai_driver_uninstall();
        twaiReady_ = false;
    }
    setTransceiverMode(TH8056_MODE_NORMAL);
    installTwaiDriver(listenOnly);
}

void IBusDriver::setRawCanStreamEnabled(bool en, uint32_t nowMs) {
    if (en != rawStreamEnabled_) { // C2DBG
        C2DBG("[C2DBG][H3 STREAM] t=%lu I-Bus raw CAN stream -> S3 %s\n", (unsigned long)nowMs, en ? "ENABLED (all frames batched)" : "DISABLED (check-control edges only)");
    }
    rawStreamEnabled_ = en;
    if (en) {
        rawStreamLeaseMs_ = nowMs;
    } else {
        batch_.count = 0U;
    }
}

void IBusDriver::emitCheckControlEdgeIfNeeded(uint16_t canId, const uint8_t* data, uint8_t dlc, uint32_t nowMs) {
    if (!router_) return;
    const int idx = ccWatchIndex(canId);
    if (idx < 0) return;

    const uint8_t n = (dlc > 8U) ? 8U : dlc;
    uint8_t rawPadded[8] = {};
    if (n > 0U && data != nullptr) {
        memcpy(rawPadded, data, n);
    }

    uint8_t shadowKey[8] = {};
    memcpy(shadowKey, rawPadded, 8U);
    if (canId == 0x108U) {
        // Ignore continuous RPM and 1/128 km/h speed jitter; forward only engine-run state or >3 km/h threshold edges.
        const bool spdValid = ((rawPadded[0] & 0x08U) == 0U) && (n >= 6U);
        const uint16_t rawSpd128 = spdValid
            ? static_cast<uint16_t>((static_cast<uint16_t>(rawPadded[4]) << 8) | rawPadded[5])
            : 0U;
        memset(shadowKey, 0, sizeof(shadowKey));
        shadowKey[0] = rawPadded[0] & 0x07U;
        shadowKey[4] = ((rawSpd128 >> 7) > 3U) ? 1U : 0U;
    } else if (canId == 0x170U) {
        // Quantize coolant byte to >= 118C threshold (raw >= 158) so gradual warm-up doesn't spam edge packets.
        shadowKey[1] = (rawPadded[1] >= 158U && rawPadded[1] < 240U) ? 1U : 0U;
        if (n >= 3U) {
            shadowKey[2] = (rawPadded[2] == 0xFFU) ? 0xFFU : 0x00U;
        }
    }

    if (ccShadowValid_[idx] && ccShadowDlc_[idx] == n &&
        memcmp(ccShadowData_[idx], shadowKey, 8U) == 0) {
        return;
    }

    ccShadowValid_[idx] = true;
    ccShadowDlc_[idx]   = n;
    memcpy(ccShadowData_[idx], shadowKey, 8U);

    IcmCanFramePayload f{};
    f.bus_id      = ICM_BUS_IBUS;
    f.frame_flags = ICM_CAN_FLAG_NONE;
    f.can_id      = canId;
    f.ts_ms       = nowMs;
    f.dlc         = n;
    memcpy(f.data, rawPadded, 8U);
    router_->send(ICM_NODE_S3_MASTER, ICM_MSG_CAN_FRAME, ICM_FLAG_NONE, &f, sizeof(f));
    dbgEdgeSent_++; // C2DBG
}

void IBusDriver::appendLogBatch(uint16_t canId, const uint8_t* data, uint8_t dlc, bool selfTx, uint32_t nowMs) {
    if (!router_) return;
    if (!rawStreamEnabled_) {
        batch_.count = 0U;
        if (!selfTx) {
            emitCheckControlEdgeIfNeeded(canId, data, dlc, nowMs);
        }
        return;
    }
    if (batch_.count == 0U) {
        batch_.bus_id     = ICM_BUS_IBUS;
        batch_.base_ts_ms = nowMs;
        batchStartMs_     = nowMs;
    }
    const uint32_t delta = nowMs - batch_.base_ts_ms;
    IcmPackedCanRecord& rec = batch_.records[batch_.count++];
    rec.dt_ms        = (delta > 0xFFFFUL) ? 0xFFFFU : static_cast<uint16_t>(delta);
    const uint8_t n  = (dlc > 8U) ? 8U : dlc;
    rec.id_dlc_flags = ICM_PACK_CAN_META(canId, n, selfTx);
    memset(rec.data, 0, sizeof(rec.data));
    if (n > 0U && data != nullptr) {
        memcpy(rec.data, data, n);
    }

    const bool isDiagFrame = (canId >= 0x500U) || (canId <= 0x10FU) || (canId >= 0x240U && canId <= 0x25FU);
    if (batch_.count >= ICM_CAN_BATCH_MAX_RECORDS || (flashSafeMode_ && isDiagFrame)) {
        flushLogBatch();
    }
}

void IBusDriver::flushLogBatch() {
    if (!router_ || batch_.count == 0U) return;
    const uint8_t payloadLen = static_cast<uint8_t>(6U + (batch_.count * sizeof(IcmPackedCanRecord)));
    const uint8_t flags      = flashSafeMode_ ? ICM_FLAG_HIGH_PRIO : ICM_FLAG_NONE;
    if (!router_->send(ICM_NODE_S3_MASTER, ICM_MSG_CAN_LOG_BATCH, flags, &batch_, payloadLen)) {
        dropCount_ += batch_.count;
        dbgBatchFail_++; // C2DBG
    } else {
        dbgBatchOk_++;                 // C2DBG
        dbgFramesFwd_ += batch_.count; // C2DBG
    }
    batch_.count = 0U;
}

bool IBusDriver::ensureTwaiRunning() {
    if (!twaiReady_) return false;
    twai_status_info_t st{};
    if (twai_get_status_info(&st) != ESP_OK) {
        return false;
    }
    if (st.state == TWAI_STATE_BUS_OFF) {
        twai_initiate_recovery();
        twai_get_status_info(&st);
    } else if (st.state == TWAI_STATE_STOPPED) {
        twai_start();
        twai_get_status_info(&st);
    }
    twaiState_  = static_cast<uint8_t>(st.state);
    twaiTxErr_  = (st.tx_error_counter > 255U) ? 255U : static_cast<uint8_t>(st.tx_error_counter);
    twaiRxErr_  = (st.rx_error_counter > 255U) ? 255U : static_cast<uint8_t>(st.rx_error_counter);
    twaiBusErr_ = st.bus_error_count;
    busOff_     = (st.state == TWAI_STATE_BUS_OFF);
    return (st.state == TWAI_STATE_RUNNING) && !busOff_;
}

void IBusDriver::poll(uint32_t nowMs, RxFrameCallback onRx, void* ctx) {
    if (!twaiReady_) return;

    if (rawStreamEnabled_ && icm_elapsed_ms(nowMs, rawStreamLeaseMs_) > 3500UL) {
        rawStreamEnabled_ = false;
        flashSafeMode_    = false;
        batch_.count      = 0U;
        dbgLeaseLapse_++; // C2DBG
        C2DBG("[C2DBG][H3 STREAM] t=%lu raw stream lease LAPSED (no S3 heartbeat w/ STREAM_IBUS for 3.5 s) -> edges only\n", (unsigned long)nowMs);
    }

    twai_message_t msg{};
    while (twai_receive(&msg, 0) == ESP_OK) {
        if (!msg.extd) {
            rxFrames_++;
            lastRxMs_ = nowMs;
            const uint16_t id = static_cast<uint16_t>(msg.identifier & 0x7FFU);
            lastRxIds_[3] = lastRxIds_[2];
            lastRxIds_[2] = lastRxIds_[1];
            lastRxIds_[1] = lastRxIds_[0];
            lastRxIds_[0] = id;
            const uint8_t dlc = (msg.data_length_code > 8U) ? 8U : msg.data_length_code;
            appendLogBatch(id, msg.data, dlc, false, nowMs);
            if (onRx) {
                onRx(msg, nowMs, ctx);
            }
        }
    }

    const uint32_t batchWaitMs = flashSafeMode_ ? 8UL : 25UL;
    if (batch_.count > 0U && (nowMs - batchStartMs_) >= batchWaitMs) {
        flushLogBatch();
    }

    if ((nowMs - lastStatusMs_) >= 100UL) {
        lastStatusMs_ = nowMs;
        twai_status_info_t st{};
        if (twai_get_status_info(&st) == ESP_OK) {
            const uint8_t prevState = twaiState_;
            twaiState_  = static_cast<uint8_t>(st.state);
            twaiTxErr_  = (st.tx_error_counter > 255U) ? 255U : static_cast<uint8_t>(st.tx_error_counter);
            twaiRxErr_  = (st.rx_error_counter > 255U) ? 255U : static_cast<uint8_t>(st.rx_error_counter);
            twaiBusErr_ = st.bus_error_count;
            busOff_     = (st.state == TWAI_STATE_BUS_OFF);
            // C2DBG: log every TWAI state change and every tx_failed increment (proves bus-off cycles)
            if (static_cast<uint8_t>(st.state) != dbgPrevState_) {
                if (st.state == TWAI_STATE_BUS_OFF) dbgBusOffEvents_++;
                C2DBG("[C2DBG][H3 TWAI] t=%lu state %s -> %s tec=%lu rec=%lu bus_err=%lu tx_failed=%lu txq=%lu busOffEvents=%lu\n",
                      (unsigned long)nowMs, c2dbgStateName(dbgPrevState_), c2dbgStateName(st.state),
                      (unsigned long)st.tx_error_counter, (unsigned long)st.rx_error_counter, (unsigned long)st.bus_error_count,
                      (unsigned long)st.tx_failed_count, (unsigned long)st.msgs_to_tx, (unsigned long)dbgBusOffEvents_);
                dbgPrevState_ = static_cast<uint8_t>(st.state);
            }
            if (st.tx_failed_count != dbgPrevTxFailed_) {
                C2DBG("[C2DBG][H3 TWAI] t=%lu tx_failed %lu -> %lu (frame abandoned) tec=%lu bus_err=%lu\n",
                      (unsigned long)nowMs, (unsigned long)dbgPrevTxFailed_, (unsigned long)st.tx_failed_count,
                      (unsigned long)st.tx_error_counter, (unsigned long)st.bus_error_count);
                dbgPrevTxFailed_ = st.tx_failed_count;
            }
            if (st.state == TWAI_STATE_BUS_OFF && prevState != TWAI_STATE_BUS_OFF) {
                twai_initiate_recovery();
            } else if (st.state == TWAI_STATE_STOPPED) {
                twai_start();
            }
        }
    }
    if (dbgProbeActive_ && icm_elapsed_ms(nowMs, dbgProbeT0_) >= 300UL) { // C2DBG
        dbgFinishTxProbe(nowMs, false);
    }
}

// C2DBG: remember counters right after an injected (Tech 2) frame was queued; ~300 ms later
// dbgFinishTxProbe() reports whether it really made it onto the wire.
void IBusDriver::dbgArmTxProbe(uint16_t canId, uint32_t ticket, uint32_t nowMs) {
    if (!twaiReady_) return;
    if (dbgProbeActive_) dbgFinishTxProbe(nowMs, true);
    twai_status_info_t st{};
    if (twai_get_status_info(&st) != ESP_OK) return;
    dbgProbeActive_    = true;
    dbgProbeId_        = canId;
    dbgProbeTicket_    = ticket;
    dbgProbeT0_        = nowMs;
    dbgProbeTxFailed0_ = st.tx_failed_count;
    dbgProbeBusErr0_   = st.bus_error_count;
    dbgProbeBusOff0_   = dbgBusOffEvents_;
}

void IBusDriver::dbgFinishTxProbe(uint32_t nowMs, bool early) {
    dbgProbeActive_ = false;
    twai_status_info_t st{};
    if (twai_get_status_info(&st) != ESP_OK) return;
    const uint32_t dErr    = st.bus_error_count - dbgProbeBusErr0_;
    const uint32_t dFailed = st.tx_failed_count - dbgProbeTxFailed0_;
    const uint32_t dBusOff = dbgBusOffEvents_ - dbgProbeBusOff0_;
    const char* verdict;
    if (dBusOff > 0U || st.state == TWAI_STATE_BUS_OFF || st.state == TWAI_STATE_RECOVERING) verdict = "FAILED: went BUS-OFF (frame never ACKed / bit errors)";
    else if (dFailed > 0U)       verdict = "FAILED: tx abandoned";
    else if (st.msgs_to_tx > 0U) verdict = "STILL PENDING: retrying (no ACK on bus?)";
    else if (dErr == 0U)         verdict = "ON WIRE OK (ACKed, no errors)";
    else                         verdict = "ON WIRE after errors";
    C2DBG("[C2DBG][H3 TXRESULT] t=%lu id=%03X ticket=%lu after %lums%s: %s | bus_err+%lu tx_failed+%lu busOff+%lu tec=%lu rec=%lu txq=%lu state=%s\n",
          (unsigned long)nowMs, dbgProbeId_, (unsigned long)dbgProbeTicket_, (unsigned long)icm_elapsed_ms(nowMs, dbgProbeT0_),
          early ? "(early: next frame)" : "", verdict, (unsigned long)dErr, (unsigned long)dFailed, (unsigned long)dBusOff,
          (unsigned long)st.tx_error_counter, (unsigned long)st.rx_error_counter, (unsigned long)st.msgs_to_tx, c2dbgStateName(st.state));
}

bool IBusDriver::transmit(uint16_t canId, const uint8_t* data, uint8_t dlc, bool selfTx, bool logToStream, uint32_t timeoutMs) {
    if (!twaiReady_ || listenOnly_) { dbgLastTxWhy_ = !twaiReady_ ? "TWAI_NOT_READY" : "LISTEN_ONLY"; dbgLastTxErr_ = 0; return false; } // C2DBG
    if (busOff_ || twaiState_ != TWAI_STATE_RUNNING) {
        if (!ensureTwaiRunning()) { dbgLastTxWhy_ = "TWAI_NOT_RUNNING(bus-off/stopped)"; dbgLastTxErr_ = 0; return false; } // C2DBG
    }
    twai_message_t tx{};
    tx.identifier       = canId & 0x7FFU;
    tx.data_length_code = (dlc > 8U) ? 8U : dlc;
    if (tx.data_length_code > 0U && data != nullptr) {
        memcpy(tx.data, data, tx.data_length_code);
    }
    const TickType_t ticks = (timeoutMs > 0U) ? pdMS_TO_TICKS(timeoutMs) : 0;
    const esp_err_t txErr = twai_transmit(&tx, ticks); // C2DBG: keep error code
    if (txErr != ESP_OK) {
        dropCount_++;
        dbgLastTxErr_ = static_cast<int>(txErr);
        dbgLastTxWhy_ = (txErr == ESP_ERR_TIMEOUT) ? "TX_QUEUE_FULL_TIMEOUT" : ((txErr == ESP_FAIL) ? "TX_QUEUE_DISABLED" : "TWAI_ERR");
        return false;
    }
    dbgLastTxErr_ = 0;
    dbgLastTxWhy_ = "QUEUED_OK";
    txFrames_++;
    if (logToStream) {
        appendLogBatch(static_cast<uint16_t>(tx.identifier), tx.data, tx.data_length_code, selfTx, millis());
    }
    return true;
}

void IBusDriver::setTransceiverMode(Th8056Mode mode) {
    switch (mode) {
        case TH8056_MODE_SLEEP:
            mode0High_ = false;
            mode1High_ = false;
            break;
        case TH8056_MODE_HV_WAKE:
            mode0High_ = false;
            mode1High_ = true;
            break;
        case TH8056_MODE_NORMAL:
        default:
            mode0High_ = true;
            mode1High_ = true;
            break;
    }
    digitalWrite(TH8056_MODE0_PIN, mode0High_ ? HIGH : LOW);
    digitalWrite(TH8056_MODE1_PIN, mode1High_ ? HIGH : LOW);
}

bool IBusDriver::sendWakePulse0x100(bool force) {
    const uint32_t t0 = millis(); // C2DBG
    if (!twaiReady_) {
        setTransceiverMode(TH8056_MODE_NORMAL);
        dbgWakeFail_++;
        C2DBG("[C2DBG][H3 HVWAKE] t=%lu ABORT: TWAI not ready (M0/M1 left NORMAL 1/1)\n", (unsigned long)t0);
        return false;
    }
    if (force && listenOnly_) {
        setListenOnly(false);
    }
    if (listenOnly_ || (!force && !allowHvWake_)) {
        setTransceiverMode(TH8056_MODE_NORMAL);
        dbgWakeFail_++;
        C2DBG("[C2DBG][H3 HVWAKE] t=%lu ABORT: %s\n", (unsigned long)t0, listenOnly_ ? "listen-only" : "HV wake not allowed (force=0)");
        return false;
    }
    bool running = !busOff_ && (twaiState_ == TWAI_STATE_RUNNING);
    if (!running) {
        for (uint8_t attempt = 0U; attempt < 8U; attempt++) {
            if (ensureTwaiRunning()) {
                running = true;
                break;
            }
            delay(1);
        }
    }
    if (!running) {
        setTransceiverMode(TH8056_MODE_NORMAL);
        dbgWakeFail_++;
        C2DBG("[C2DBG][H3 HVWAKE] t=%lu ABORT: TWAI not RUNNING after 8 recovery attempts (state=%u)\n", (unsigned long)t0, twaiState_);
        return false;
    }

    setTransceiverMode(TH8056_MODE_HV_WAKE);
    const bool m0InWake = mode0High_, m1InWake = mode1High_; // C2DBG
    delayMicroseconds(200);

    twai_message_t tx{};
    tx.identifier       = 0x100U;
    tx.data_length_code = 0U;
    tx.ss               = 1; // Single-shot HV wake frame avoids endless retries on sleeping bus
    const bool txOk     = (twai_transmit(&tx, pdMS_TO_TICKS(15)) == ESP_OK);
    uint16_t drainUs = 0xFFFFU;      // C2DBG: time until TX queue drained (0xFFFF = never)
    twai_status_info_t stAfter{};    // C2DBG
    if (txOk) {
        txFrames_++;
        twai_status_info_t st{};
        for (uint16_t elapsedUs = 0U; elapsedUs < 10000U; elapsedUs += 200U) {
            if (twai_get_status_info(&st) == ESP_OK && st.msgs_to_tx == 0U) {
                drainUs = elapsedUs;
                break;
            }
            delayMicroseconds(200);
        }
        delayMicroseconds(1800); // Finish shifting 33.333 kbps HV wake frame before returning to NORMAL
    }
    setTransceiverMode(TH8056_MODE_NORMAL);
    lastWakePulseMs_ = millis();
    twai_get_status_info(&stAfter); // C2DBG: tx_failed_count tells whether the single-shot got an ACK
    if (txOk) dbgWakeOk_++; else dbgWakeFail_++;
    C2DBG("[C2DBG][H3 HVWAKE] t=%lu id=100 dlc=0 single-shot queued=%d M0/M1 during wake=%d/%d (expect 0/1) -> back to %d/%d | "
          "drain=%s%uus tx_failed_total=%lu arb_lost=%lu bus_err=%lu tec=%lu rec=%lu state=%d dur=%lums\n",
          (unsigned long)t0, txOk ? 1 : 0, m0InWake ? 1 : 0, m1InWake ? 1 : 0, mode0High_ ? 1 : 0, mode1High_ ? 1 : 0,
          (drainUs == 0xFFFFU) ? "NOT_DRAINED/" : "", (drainUs == 0xFFFFU) ? 10000U : drainUs,
          (unsigned long)stAfter.tx_failed_count, (unsigned long)stAfter.arb_lost_count, (unsigned long)stAfter.bus_error_count,
          (unsigned long)stAfter.tx_error_counter, (unsigned long)stAfter.rx_error_counter, (int)stAfter.state,
          (unsigned long)(lastWakePulseMs_ - t0));
    return txOk;
}

void IBusDriver::dbgPrintSummary(uint32_t nowMs) const {
    twai_status_info_t st{};
    const bool haveSt = twaiReady_ && (twai_get_status_info(&st) == ESP_OK);
    C2DBG("[C2DBG][SUM IBUS] t=%lu twaiReady=%d listenOnly=%d state=%d tec=%lu rec=%lu bus_err=%lu tx_failed=%lu arb_lost=%lu "
          "rxq=%lu txq=%lu rx_missed=%lu rx_overrun=%lu | M0/M1=%d/%d allowHv=%d | rawStream=%d flashSafe=%d lapses=%lu | "
          "rx=%lu tx=%lu drops=%lu fwdFrames=%lu batchOk=%lu batchFail=%lu edges=%lu | wakeOk=%lu wakeFail=%lu lastTx=%s(%d)\n",
          (unsigned long)nowMs, twaiReady_ ? 1 : 0, listenOnly_ ? 1 : 0, haveSt ? (int)st.state : -1,
          (unsigned long)st.tx_error_counter, (unsigned long)st.rx_error_counter, (unsigned long)st.bus_error_count,
          (unsigned long)st.tx_failed_count, (unsigned long)st.arb_lost_count, (unsigned long)st.msgs_to_rx,
          (unsigned long)st.msgs_to_tx, (unsigned long)st.rx_missed_count, (unsigned long)st.rx_overrun_count,
          mode0High_ ? 1 : 0, mode1High_ ? 1 : 0, allowHvWake_ ? 1 : 0, rawStreamEnabled_ ? 1 : 0, flashSafeMode_ ? 1 : 0,
          (unsigned long)dbgLeaseLapse_, (unsigned long)rxFrames_, (unsigned long)txFrames_, (unsigned long)dropCount_,
          (unsigned long)dbgFramesFwd_, (unsigned long)dbgBatchOk_, (unsigned long)dbgBatchFail_, (unsigned long)dbgEdgeSent_,
          (unsigned long)dbgWakeOk_, (unsigned long)dbgWakeFail_, dbgLastTxWhy_, dbgLastTxErr_);
    // C2DBG: raw transceiver pin activity (5 ms window). With the car awake (ignition ON) the I-Bus
    // carries continuous traffic, so RxD must toggle. RxD stuck HIGH (0% low, 0 edges) = TH8056 not
    // seeing/driving the bus (no VBAT/GND, bus wire open, sleep mode) or car asleep.
    uint32_t rxLow = 0U, rxEdges = 0U, txLow = 0U, txEdges = 0U;
    c2dbgSamplePin(PIN_C6_2_IBUS_RX, 5000U, rxLow, rxEdges);
    c2dbgSamplePin(PIN_C6_2_IBUS_TX, 1000U, txLow, txEdges);
    C2DBG("[C2DBG][SUM PINS] t=%lu IBUS RxD(GPIO%d) low=%lu%% edges=%lu /5ms | TxD(GPIO%d) low=%lu%% edges=%lu /1ms | TH8056 M0(GPIO%d)=%d M1(GPIO%d)=%d | busOffEvents=%lu\n",
          (unsigned long)nowMs, PIN_C6_2_IBUS_RX, (unsigned long)rxLow, (unsigned long)rxEdges,
          PIN_C6_2_IBUS_TX, (unsigned long)txLow, (unsigned long)txEdges,
          TH8056_MODE0_PIN, gpio_get_level(static_cast<gpio_num_t>(TH8056_MODE0_PIN)),
          TH8056_MODE1_PIN, gpio_get_level(static_cast<gpio_num_t>(TH8056_MODE1_PIN)),
          (unsigned long)dbgBusOffEvents_);
}

void IBusDriver::wakeBusIfNeeded(uint32_t nowMs) {
    if (!mode0High_ || !mode1High_) {
        setTransceiverMode(TH8056_MODE_NORMAL);
    }
    if (listenOnly_ || !allowHvWake_) {
        return;
    }
    if (!isHealthy(nowMs) && (lastWakePulseMs_ == 0U || icm_elapsed_ms(nowMs, lastWakePulseMs_) >= 1500UL)) {
        sendWakePulse0x100();
    }
}

bool IBusDriver::isHealthy(uint32_t nowMs) const {
    return twaiReady_ && !busOff_ && rxFrames_ > 0U && (icm_elapsed_ms(nowMs, lastRxMs_) <= 2500UL);
}

void IBusDriver::fillBusDiag(IcmBusDiagPayload& out) const {
    out.twai_state    = static_cast<uint8_t>(twaiState_ | (listenOnly_ ? ICM_TWAI_DIAG_LISTEN_ONLY_BIT : 0U));
    out.th8056_mode   = static_cast<uint8_t>((mode0High_ ? 0x01U : 0x00U) | (mode1High_ ? 0x02U : 0x00U));
    out.tec           = twaiTxErr_;
    out.rec           = twaiRxErr_;
    out.bus_err       = twaiBusErr_;
    out.can_rx_frames = rxFrames_;
    out.can_tx_frames = txFrames_;
    for (uint8_t i = 0; i < 4U; i++) {
        out.last_rx_ids[i] = lastRxIds_[i];
    }
    out.hpd_tx_frames = 0U;
    out.hpd_rx_frames = 0U;
}
