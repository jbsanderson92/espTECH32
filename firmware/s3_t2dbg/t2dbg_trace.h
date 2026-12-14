// =============================================================================
// debug_tech2_can / s3_t2dbg / t2dbg_trace.h
// -----------------------------------------------------------------------------
// Lock-free SPSC trace ring for the Tech 2 <-> CANdi <-> C6 CAN bridge.
//
//   Producer : Core 0 "t2_dual_cpu" emulation task (Musashi bus callbacks,
//              serviceCandiCanQueues, pumpCandiSerialSlice). Must never block
//              or print -> it only copies a 32-byte record into the ring.
//   Consumer : Core 1 Arduino loop() (tech2ModeLoop) drains & prints.
//
// Events produced directly on Core 1 (COBS TX/ACK/heartbeat handling) are
// printed immediately and never enter this ring.
// =============================================================================
#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <string.h>

namespace t2dbg {

enum EvType : uint8_t {
    EV_NONE = 0,
    // Hop 1: Tech 2 16550 UART <-> CANdi SCI, TPU presence, crosspoint
    EV_U2C_FRAME,      // chip=queued(1)/dropped(0), w=len, data=first 8 bytes
    EV_C2U_FRAME,      // w=byte count up to BREAK, data=first 8 bytes
    EV_XPT,            // w=cols6, x=cols7, chip=uartb_connected
    EV_TPU,            // chip=kind (1=CIER announce, 2=HSRR0 reset-presence, 3=lockstep announce), x=(CIER<<16)|CISR
    EV_CANDI_ACTIVE,   // chip=new state
    // Hop 2: CANdi -> SJA1000 config / TX request / TX completion
    EV_SJA_MOD,        // chip, b=oldMOD, c=newMOD, id=(BTR0<<8)|BTR1, w=(IER<<8)|CDR, x=OCR, data[0..3]=ACR, data[4..7]=AMR
    EV_SJA_TXREQ,      // chip, b=dlc, c=bit0 hvWakeCap, id, x=ticket, w=(PORTQS<<8)|DDRQS, u8x=PQSPAR, data
    EV_SJA_TXREJ,      // chip, b=reason, w=MOD, id=raw TXbuf[0..1]
    EV_SJA_ABORT,      // chip, x=ticket
    EV_SJA_TXDONE,     // chip, c=source, x=ticket, w=rtt ms (clamped)
    EV_SJA_TXQ_FULL,   // chip, x=ticket
    // Hop 4: C6 RX -> SJA1000 accept/filter -> IRQ -> CANdi read
    EV_RX,             // chip, b=dlc, c=result, id, w=(BTR0<<8)|BTR1 (actual regs), u8x=MOD, data
    EV_RX_REL,         // chip, b=dlc, id  (CANdi released RX buffer = frame consumed by firmware)
    EV_IRQ_ACK,        // chip=level, x=vector
};

enum TxRejReason : uint8_t {
    REJ_NOT_PELICAN = 1,
    REJ_IN_RESET    = 2,
    REJ_MODE_BITS   = 3, // MOD LOM/STM/SM set
    REJ_BUSY        = 4, // previous TX still pending (TBS=0)
    REJ_EXT_FRAME   = 5,
    REJ_RTR_FRAME   = 6,
    REJ_SRR_ONLY    = 7, // CMR self-reception request (unsupported by emulator)
};

enum TxDoneSrc : uint8_t {
    DONE_ACK_OK      = 1,
    DONE_ACK_FAIL    = 2, // C6 replied tx_ok=0 but emulator still completes as success
    DONE_TIMEOUT     = 3, // 500 ms watchdog auto-complete (no ACK received)
    DONE_CHIP1       = 4, // mid-speed chip 1: instant fake completion
    DONE_IGN_CANCEL  = 5, // ACK matched a cancelled ticket (dropped)
    DONE_IGN_STALE   = 6, // ACK ticket did not match pending ticket (dropped)
};

enum RxResult : uint8_t {
    RX_ACCEPT        = 1,
    RX_REJ_BTR       = 2,
    RX_REJ_MODE      = 3, // reset / not PeliCAN / dual-filter (AFM=0) / STM / SM
    RX_REJ_FILTER    = 4,
    RX_DEFER         = 5, // FIFO full & IRQ routed -> left in candiRxQ
    RX_OVERRUN       = 6,
};

struct Evt {
    uint32_t ms;
    uint8_t  type;
    uint8_t  chip;
    uint8_t  b;
    uint8_t  c;
    uint16_t id;
    uint16_t w;
    uint32_t x;
    uint8_t  u8x;
    uint8_t  pad[7];
    uint8_t  data[8];
};
static_assert(sizeof(Evt) == 32, "t2dbg::Evt size");

static constexpr uint32_t RING_CAP = 512U; // power of two, 16 KB

struct Ring {
    Evt               buf[RING_CAP];
    volatile uint32_t head = 0U; // written by producer
    volatile uint32_t tail = 0U; // written by consumer
    volatile uint32_t drops = 0U;

    inline void push(const Evt& e) {
        const uint32_t h = head;
        if ((h - tail) >= RING_CAP) { drops = drops + 1U; return; }
        buf[h & (RING_CAP - 1U)] = e;
        __sync_synchronize();
        head = h + 1U;
    }
    inline bool pop(Evt& out) {
        const uint32_t t = tail;
        if (t == head) return false;
        __sync_synchronize();
        out = buf[t & (RING_CAP - 1U)];
        __sync_synchronize();
        tail = t + 1U;
        return true;
    }
};

// Per-SJA1000 counters (written by Core 0, read by Core 1 for summaries)
struct ChipCnt {
    volatile uint32_t rxIn, rxAcc, rejBtr, rejMode, rejFilt, deferEv, overrun, rxRel;
    volatile uint32_t irqAck, irReadsNz, txReq, txRej, doneAck, doneFail, doneTimeout, doneIgn, txqFull;
};

// Verbosity for per-frame RX/READ logs:
//   0=off, 1=diag IDs only (default), 2=all IDs on all chips (floods at 850 fps P-Bus!),
//   3=ALL I-Bus (chip2) frames + diag IDs only on P-Bus (recommended for I-Bus debugging)
extern volatile uint8_t g_idMode;
extern Ring*            g_ring;
extern ChipCnt          g_cnt[3];

static inline bool isDiagId(uint16_t id) {
    return id >= 0x500U || id <= 0x10FU || (id >= 0x240U && id <= 0x25FU);
}
static inline bool wantFrame(uint8_t chip, uint16_t id) {
    if (g_idMode == 2U) return true;
    if (g_idMode == 3U) return (chip == 2U) || isDiagId(id);
    return g_idMode == 1U && isDiagId(id);
}

static inline void emit(uint8_t type, uint8_t chip, uint8_t b, uint8_t c, uint16_t id, uint16_t w,
                        uint32_t x, const uint8_t* data = nullptr, uint8_t n = 0U, uint8_t u8x = 0U) {
    if (!g_ring) return;
    Evt e{};
    e.ms   = millis();
    e.type = type; e.chip = chip; e.b = b; e.c = c; e.id = id; e.w = w; e.x = x; e.u8x = u8x;
    if (data && n) memcpy(e.data, data, (n > 8U) ? 8U : n);
    g_ring->push(e);
}

} // namespace t2dbg
