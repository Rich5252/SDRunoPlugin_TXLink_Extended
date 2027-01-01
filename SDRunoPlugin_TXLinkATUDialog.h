#pragma once
#include <mutex>
#include <chrono>
#include <string>
#include <fstream>
#include <deque>
#include <Windows.h>

#include <nana/gui.hpp>
#include <nana/gui/widgets/button.hpp>
#include <nana/gui/widgets/label.hpp>
#include <nana/gui/widgets/textbox.hpp>
#include <nana/gui/timer.hpp>

#include "SDRunoSDK.h"
#include "ATU_AutoTune.h"


// TODO: Change these numbers to the height and width of your form
#define dialogFormWidth (297)
#define dialogFormHeight (350)		//2026-12-30: +ATU serial monitor below the controls

class SDRunoPlugin_TXLinkForm;

class SDRunoPlugin_TemplateATUDialog : public nana::form
{

public:

	SDRunoPlugin_TemplateATUDialog(SDRunoPlugin_TXLinkForm& parent, IUnoPluginController& controller);
	~SDRunoPlugin_TemplateATUDialog();

	void Run();

private:

	void Setup();
	void SaveLocation();
	int LoadX();
	int LoadY();
	void lIncBtn_clicked();
	void lDecBtn_clicked();
	void cIncBtn_clicked();
	void cDecBtn_clicked();
	void BankBtn_clicked();
	void IOtogBtn_clicked();
	void SaveBtn_clicked();
	void CancelBtn_clicked();
	void QueryBtn_clicked();

	// ---------------- auto-tune ----------------
	void AutoBtn_clicked();
	void AutoTick();										// called from m_timer
	void AutoStop(const std::string& why, bool applyBest);	// RF off, restore level & mode, optionally apply best
	void CarrierOn();
	void CarrierOff();
	void SendSetting(const atu::Setting& s);
	bool LoadStart(double freqHz, atu::Setting& s);			// built-in seed, when the ATU's live setting can't be read
	std::string BandKey(double freqHz);
	double GetTargetPower();
	void Status(const std::string& msg);
	long ElapsedMs() const;

	enum class AutoState { Idle, QueryATU, RFoff, Relays, WaitReading, Finishing };
	AutoState m_aState = AutoState::Idle;
	atu::BankModel m_bank;							// keep in step with Lvalues/Cvalues in the ATU sketch
	atu::AutoTuner m_tuner{ m_bank };
	atu::Setting m_curSetting;
	std::chrono::steady_clock::time_point m_stateStart;
	std::chrono::steady_clock::time_point m_tuneStart;
	uint32_t m_countAtOn = 0;
	double m_freqHz = 0;							// tune frequency: dial + m_tuneDF
	int m_tuneDF = 0;								// tune carrier offset from the dial ({O1,<Hz>})
	double m_level = 10;								// test TX level (%) being used
	double m_userLevel = 50;							// user's TX level, restored at the end
	std::string m_userLevelStr;
	bool m_useExtPA = false;							// tune through the ext PA: level sent as {P}, else {L}
	int m_levelSign = 1;								// local {L} keeps the user's sign (negative = local PA path off)
	void SendLevel(int pct);							// test level, as {P} or {L} to match the active path
	void RestoreLevel();								// user's level back, on the same path
	int m_powerIter = 0;
	bool m_powerDone = false;
	bool m_carrierOn = false;
	double m_achievedFwd = 0;							// FWD reading at the test level
	int m_revBumps = 0;								// power steps taken because REV read below the floor
	const double MaxLevelStep = 1.4;				// largest level (amplitude) step: about 2x power, re-read each time
	// --- log: console + <Documents>\TXLink_ATU_autotune.log, one block per tune ---
	std::ofstream m_logFile;
	void LogOpen();
	void Log(const std::string& line);
	void Send(const std::string& cmd);					// SendSerialMsg + log
	void DrainTXtext();								// log the TX's plain-text replies; remembers a trip line
	std::string m_tripLine;

	// --- ATU USB serial monitor (2026-12-30): read-only, open while this window is open ---
	// The plugin never writes to this port: the ATU's RX is driven by the ESP module link, and commands still go that
	// way. What the ATU prints (e.g. the "Live now" line of {?}) is shown below the controls and read by the auto-tune.
	HANDLE m_atuH = INVALID_HANDLE_VALUE;
	std::string m_atuCom;							// e.g. "COM16", config key TXLink.ATUcom
	std::string m_atuPartial;						// bytes since the last newline
	std::deque<std::string> m_atuLines;				// last AtuShowLines lines, shown in AtuTb
	const size_t AtuShowLines = 8;
	void AtuOpen();
	void AtuClose();
	void AtuPoll();									// from the 50 ms timer: read whatever has arrived
	void AtuLine(const std::string& line);			// show, log during a tune, parse "Live now"
	bool m_liveValid = false;						// a "Live now" line arrived since the last {?}
	atu::Setting m_live;
	long m_liveF = 0;
	long m_atuF = 0, m_atuL = -1;					// "f = ..." and "L = <bits> <nH>" lines of the ATU's status reply
	void AutoBegin(bool useLive);					// second half of the Auto start, after the ATU query
	double m_prevFwd = -1;							// previous report while waiting for a steady reading
	// With no carrier the bridge reads about F 0.2 / R 0.03 W (detector offsets): a reading at or below this is
	// "carrier not on yet", not a measurement.
	const double IdleFwdW = 0.3;
	const double SteadyFrac = 0.15;					// two reports within 15% = carrier has settled
	bool m_fwdRecheck = false;							// take m_achievedFwd again at the next reading
	bool m_finishApply = false;							// apply best setting when Finishing
	std::string m_finishWhy;
	void AutoFinish();									// second half of AutoStop, after the carrier has stopped

	// timing (ms)
	const long RFoffSettleMs = 60;		// after {X0} before switching relays
	const long RelaySettleMs = 250;		// ATU: up to three SetAll() at ~50 ms each, 115200 baud module link
	const long MinOnMs = 300;			// carrier on before trusting a reading
	const long ReadingTimeoutMs = 2500;	// no fresh SWR reading -> abort
	const long MaxTuneMs = 40000;		// total auto-tune time limit (tune guard {G45} outlasts it)
	// ESP SWR trip (config.h SWR_TRIP_MAX 3.0, SWR_TRIP_FWD_MIN_W 1.0): TX is dropped if SWR > 3 with 1 W or more
	// forward. Tuning probes go well above 3:1, so the test power is kept below 1 W where the trip is not armed.
	// 2026-12-30: the ESP's tune guard {G<s>} (in force while the tune carrier {O1} is on) swaps that rule for FWD > 10 W / REV > 5 W, so
	// the tune can run at a few watts, where the bridge reads REV. Without that ESP firmware the 3:1 trip still
	// fires on the first bad probe and the tune stops with "TX tripped".
	// At a constant drive, FWD at the bridge rises at a bad match: 28 MHz went from 4.8 W (SWR 1.5) to 10.5 W
	// (SWR 6.4) at the same PA drive and tripped the guard, and 4 W still tripped there. Two power levels:
	//  - search: probes can land anywhere, so FWD target <= guard / 3.3 (3 W). Bad matches give a big REV anyway.
	//  - polish: once REV reads below the floor the setting is near the match and the engine moves one or two
	//    codes at a time, where FWD hardly changes, so the power goes up to PolishFwdW to read the small REV.
	//    Any bigger move drops back to the search drive before the carrier comes on.
	// 2026-12-31: Tune W sets the power. It is the POLISH power (near the match, where the REV floor decides the
	// resolution); search = polish / 2.3; the ESP guard ({G45,<W>}) trips at 1.5 x polish. The ESP clamps that to
	// its TUNE_GUARD_FWD_CEIL_W (20 W), so polish is at most 20 / 1.5 = 13 W; the reply gives the limit applied.
	const double GuardCeilW = 20.0;					// ESP config.h TUNE_GUARD_FWD_CEIL_W
	double m_polishW = 7.0;							// set from Tune W at each start (SetPowers)
	double m_searchW = 3.0;
	double m_guardW = 10.0;
	double MaxTuneFwdW = 4.5;						// search readings above this are not accepted as "power set"
	void SetPowers(double guardW);					// all four from the guard limit
	bool m_guardConfirmed = false;					// ESP replied "tune guard ON ..."
	bool m_guardExtPA = false;						// ...and said "ext PA ON"
	const double DefaultTuneW = 7.0;				// polish W when the box is empty
	double m_searchLevel = 0;						// drive % that gave the search target
	bool m_polishPower = false;						// drive raised for the polish
	// REV below this is not trusted as a real reading: the bridge's diode knee and the ESP's 2-count floor
	// (about 0.016 W) make small reflections read 0. Such a reading counts as "SWR at most this good".
	// 2026-12-31: with the carrier OFF the bridge reads R 0.03 W (detector offset), and on 24 MHz nearly every
	// reading was R 0.03-0.04 - i.e. nothing real. A REV at or below this counts as unreadable (was "< 0.03",
	// which never fired, so the polish power never came in).
	const double RevFloorW = 0.04;
	// guard command is "{G45,<W>}": 45 s is longer than MaxTuneMs; it ends anyway on {G0}, {D}, {M} or a trip
	const long GuardConfirmMs = 1000;				// wait this long for the ESP's guard reply before the first carrier
	const std::string TUNE_GUARD_OFF = "{G0}";

	// Test carrier (2027-01-01): the ESP's tune carrier {O1,<offset Hz>} / {O0} - a steady carrier at dial + offset in
	// whatever mode is set, at the {P} / {L} level; the TX mode, its presets and {Y} are not touched. The offset comes
	// from the mode radio buttons (ModeTxOffsetHz): WSJT-X's DF in the digital modes, 0 in RTTY, CW, SSB and 2T.
	const std::string TUNE_OFF_CMD = "{O0}";
	std::string TuneOnCmd() const { return "{O1," + std::to_string(m_tuneDF) + "}"; }

	// TODO: Now add your UI controls here
	nana::button lIncBtn{ *this, nana::rectangle(20, 85, 40, 20) };
	nana::button lDecBtn{ *this, nana::rectangle(80, 85, 40, 20) };
	nana::label lIncLbl{ *this, nana::rectangle(140, 85, 40, 20) };
	nana::button cIncBtn{ *this, nana::rectangle(20, 115, 40, 20) };
	nana::button cDecBtn{ *this, nana::rectangle(80, 115, 40, 20) };
	nana::label cIncLbl{ *this, nana::rectangle(140, 115, 40, 20) };
	nana::button BankBtn{ *this, nana::rectangle(20, 145, 40, 20) };
	nana::button IOtogBtn{ *this, nana::rectangle(80, 145, 40, 20) };
	nana::label IOtogLbl{ *this, nana::rectangle(140, 145, 40, 20) };
	nana::button SaveBtn{ *this, nana::rectangle(20, 175, 40, 20) };
	nana::button CancelBtn{ *this, nana::rectangle(140, 175, 40, 20) };
	nana::button QueryBtn{ *this, nana::rectangle(80, 175, 40, 20) };

	nana::button AutoBtn{ *this, nana::rectangle(20, 10, 60, 20) };
	nana::label PwrLbl{ *this, nana::rectangle(90, 13, 45, 20) };
	nana::textbox PwrTb{ *this, nana::rectangle(140, 10, 40, 20) };
	nana::label StatusLbl{ *this, nana::rectangle(20, 33, 260, 50) };
	nana::textbox AtuTb{ *this, nana::rectangle(20, 215, 190, 125) };	// ATU output, ~8 lines x 24 chars
	nana::timer m_timer;

	SDRunoPlugin_TXLinkForm & m_parent;
	IUnoPluginController & m_controller;

	std::mutex m_lock;
};
