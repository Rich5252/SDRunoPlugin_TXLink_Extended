#pragma once
//---------------------------------------------------------------------------
// TXtiming.h - FT8/FT4/FT2 transmit start timing (2027-01-02)
//
// WSJT-X/WS puts silence at the start of its TX audio so the signal begins
// 500 ms (FT8), 300 ms (FT4) or 150 ms (FT2) into the slot. We do not use the
// audio, so the same start time is produced here with the {Vn} delay.
//
// netLag = value sent by RTCupdate (less the Settings RTCdelayOffset, normally 0)
//        = PC clock lag behind true UTC - "TX UTC delay"
// so "TX UTC delay" is now a TRIM: 0 = WSJT-X timing, +ve = later, -ve = earlier.
//
// Pure functions, no Windows or Nana dependency, so they can be tested alone.
//---------------------------------------------------------------------------
#include <algorithm>
#include <cstdint>
#include <string>

namespace TXtiming
{
    // Time from writing {X1} to RF: USB serial + command parsing + 5 ms relay (estimate, adjust if measured)
    constexpr long TX_CHAIN_MS = 10;

    // WS sends "Transmitting" 0-100 ms after the PC slot start. Only start ahead of it when that would be
    // too late by more than this. (WS sends new message text at slot start, so an early start can send a
    // moment of the previous message - not worth it for a small gain.)
    constexpr long PREEMPT_MIN_MS = 100;

    // Extra lead for the 50 ms UDP poll and the form timer; {Vn} takes up whatever is not used
    constexpr long PREEMPT_LEAD_MS = 90;
    constexpr long PREEMPT_MAX_MS = 500;

    inline long SlotPeriod(const std::string& mode)   { return mode == "FT2" ? 3750 : mode == "FT4" ? 7500 : 15000; }
    inline long NominalStart(const std::string& mode) { return mode == "FT2" ? 150 : mode == "FT4" ? 300 : 500; }
    inline long EndMargin(const std::string& mode)    { return mode == "FT2" ? 0 : mode == "FT4" ? 50 : 150; }

    // Wanted RF start relative to the PC clock's slot start (negative = before it)
    inline long TargetOnPC(const std::string& mode, int netLag) { return NominalStart(mode) - netLag; }

    // How long before the PC slot start to begin TX without waiting for WS. 0 = let WS start it.
    inline long PreemptLead(const std::string& mode, int netLag)
    {
        long target = TargetOnPC(mode, netLag);
        if (target >= -PREEMPT_MIN_MS) return 0;
        return (std::min)(PREEMPT_LEAD_MS - target, PREEMPT_MAX_MS);
    }

    struct Start
    {
        long delayMs;       // {Vn} start delay
        long millisToEnd;   // {Wn} time left in the true slot when RF starts
        long lateMs;        // how late RF is against the wanted start (0 = on time)
    };

    // Call immediately before writing {V}{W}{X1}
    inline Start CalcStart(const std::string& mode, uint64_t pcNowMs, int netLag)
    {
        const long period = SlotPeriod(mode);
        long pos = static_cast<long>(pcNowMs % static_cast<uint64_t>(period));
        if (pos > period * 85 / 100) pos -= period;     // preemptive start: just before the slot (WS never starts after 75%)

        const long wait = TargetOnPC(mode, netLag) - (pos + TX_CHAIN_MS);
        Start s;
        s.delayMs = (std::max)(0L, wait);
        s.lateMs = (std::max)(0L, -wait);
        s.millisToEnd = (std::max)(1L, period - NominalStart(mode) - s.lateMs - EndMargin(mode));   // never 0: {W0} = stop
        return s;
    }
}
