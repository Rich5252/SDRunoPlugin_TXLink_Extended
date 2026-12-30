#include <sstream>
#ifdef _WIN32
#include <Windows.h>
#endif

#include "SDRunoPlugin_TXLinkATUDialog.h"
#include "SDRunoPlugin_TXLinkForm.h"
#include "resource.h"
#include <io.h>
#include <shlobj.h>
#include <cmath>
#include <iomanip>
#include <iostream>

// Constructor implementation
SDRunoPlugin_TemplateATUDialog::SDRunoPlugin_TemplateATUDialog(SDRunoPlugin_TXLinkForm& parent, IUnoPluginController& controller) :
	//nana::form(parent, nana::API::make_center(parent, dialogFormWidth, dialogFormHeight), nana::appearance(true, false, true, false, false, false, false)),
	nana::form(nana::API::make_center(dialogFormWidth, dialogFormHeight), nana::appearance(true, false, true, false, false, false, false)),
	m_parent(parent),
	m_controller(controller)
{
	Setup();
}


// Form deconstructor
SDRunoPlugin_TemplateATUDialog::~SDRunoPlugin_TemplateATUDialog()
{
	// **This Should not be necessary, but just in case - we are going to remove all event handlers
	// previously assigned to the "destroy" event to avoid memory leaks;
	this->events().destroy.clear();
	if (m_carrierOn) { m_parent.SendSerialMsg(TUNE_OFF_CMD); }		//never leave a carrier running
}

// Start Form and start Nana UI processing
void SDRunoPlugin_TemplateATUDialog::Run()
{	
	show();
	nana::exec();
}

int SDRunoPlugin_TemplateATUDialog::LoadX()
{
	std::string tmp;
	m_controller.GetConfigurationKey("TXLink.Xsettings", tmp);
	if (tmp.empty())
	{
		tmp = "0";
		//?std::lock_guard<std::mutex> l(m_lock); 
		m_controller.SetConfigurationKey("TXLink.Xsettings", tmp);		//default
	}
	return stoi(tmp);
}

// Load Y from the ini file (if exists)
// TODO: Change Template to plugin name
int SDRunoPlugin_TemplateATUDialog::LoadY()
{
	std::string tmp;
	m_controller.GetConfigurationKey("TXLink.Ysettings", tmp);
	if (tmp.empty())
	{
		tmp = "0";
		//?std::lock_guard<std::mutex> l(m_lock); 
		m_controller.SetConfigurationKey("TXLink.Ysettings", tmp);		//default
	}
	return stoi(tmp);
}

// Create the settings dialog form
void SDRunoPlugin_TemplateATUDialog::Setup()
{
	// TODO: Form code starts here

	// Load X and Y locations for the dialog from the ini file (if exists)
	int posX = LoadX();
	int posY = LoadY();
	move(posX, posY);

	// This code sets the plugin size and title
	size(nana::size(dialogFormWidth, dialogFormHeight));
	caption("ATU Tune");
	events().unload([&] {
		if (m_aState != AutoState::Idle)
		{
			//closing mid-tune: carrier off, restore level and mode. Relays stay where they are (RF is off).
			CarrierOff();
			Send(TUNE_GUARD_OFF);
			RestoreLevel();
			m_parent.RestoreTXmode();
			m_aState = AutoState::Idle;
		}
		SaveLocation();
		});

	// Set the forms back color to black to match SDRuno's settings dialogs
	this->bgcolor(nana::colors::black);

	// TODO: Extra form code goes here
	lIncBtn.caption("Incr l");
	lIncBtn.edge_effects(true);
	lIncBtn.events().click([&]
		{
			lIncBtn_clicked();
		});
	lIncLbl.caption("0");
	lIncLbl.bgcolor(nana::colors::black);
	lIncLbl.fgcolor(nana::colors::white);

	lDecBtn.caption("Decr l");
	lDecBtn.edge_effects(true);
	lDecBtn.events().click([&]
		{
			lDecBtn_clicked();
		});

	cIncBtn.caption("Incr c");
	cIncBtn.edge_effects(true);
	cIncBtn.events().click([&]
		{
			cIncBtn_clicked();
		});
	cIncLbl.caption("0");
	cIncLbl.bgcolor(nana::colors::black);
	cIncLbl.fgcolor(nana::colors::white);

	cDecBtn.caption("Decr c");
	cDecBtn.edge_effects(true);
	cDecBtn.events().click([&]
		{
			cDecBtn_clicked();
		});

	BankBtn.caption("Bank");
	BankBtn.edge_effects(true);
	BankBtn.events().click([&]
		{
			BankBtn_clicked();
		});

	IOtogBtn.caption("IO Tog");
	IOtogBtn.edge_effects(true);
	IOtogBtn.events().click([&]
		{
			IOtogBtn_clicked();
		});

	IOtogLbl.caption("o");
	IOtogLbl.bgcolor(nana::colors::black);
	IOtogLbl.fgcolor(nana::colors::white);

	SaveBtn.caption("Save");
	SaveBtn.edge_effects(true);
	SaveBtn.events().click([&]
		{
			SaveBtn_clicked();
		});

	CancelBtn.caption("Cancel");
	CancelBtn.edge_effects(true);
	CancelBtn.events().click([&]
		{
			CancelBtn_clicked();
		});

	QueryBtn.caption("Query");
	QueryBtn.edge_effects(true);
	QueryBtn.events().click([&]
		{
			QueryBtn_clicked();
		});


	AutoBtn.caption("Auto");
	AutoBtn.edge_effects(true);
	AutoBtn.events().click([&]
		{
			AutoBtn_clicked();
		});

	PwrLbl.caption("Tune W");
	PwrLbl.bgcolor(nana::colors::black);
	PwrLbl.fgcolor(nana::colors::white);
	{
		std::string tmp;
		m_controller.GetConfigurationKey("TXLink.ATUtuneW", tmp);
		PwrTb.caption(tmp.empty() ? "5" : tmp);		//target FWD watts during the tune (ESP tune guard allows up to 10 W)
	}
	PwrTb.multi_lines(false);

	StatusLbl.caption("");
	StatusLbl.bgcolor(nana::colors::black);
	StatusLbl.fgcolor(nana::colors::white);

	m_timer.interval(std::chrono::milliseconds(50));
	// this next call sets the code to be executed after every interval
	m_timer.elapse([&] {
		AutoTick();
		});
	m_timer.start();

}

void SDRunoPlugin_TemplateATUDialog::lIncBtn_clicked()
{
	if (m_parent.SendSerialMsg("{+l}"))
	{
		lIncLbl.caption(std::to_string(stoi(lIncLbl.caption()) + 1));
	}
}

void SDRunoPlugin_TemplateATUDialog::lDecBtn_clicked()
{
	if (m_parent.SendSerialMsg("{-l}"))
	{
		lIncLbl.caption(std::to_string(stoi(lIncLbl.caption()) - 1));
	}
}

void SDRunoPlugin_TemplateATUDialog::cIncBtn_clicked()
{
	if (m_parent.SendSerialMsg("{+c}"))
	{
		cIncLbl.caption(std::to_string(stoi(cIncLbl.caption()) + 1));
	}
}

void SDRunoPlugin_TemplateATUDialog::cDecBtn_clicked()
{
	if (m_parent.SendSerialMsg("{-c}"))
	{
		cIncLbl.caption(std::to_string(stoi(cIncLbl.caption()) - 1));
	}
}

void SDRunoPlugin_TemplateATUDialog::BankBtn_clicked()
{
	std::string strBank = "{b}";
	m_parent.SendSerialMsg(strBank);			//toggle TuneBank
}

void SDRunoPlugin_TemplateATUDialog::IOtogBtn_clicked()
{
	string strIO = "i";
	if (IOtogLbl.caption() != "o")
	{
		strIO = "o";
	}
	if (m_parent.SendSerialMsg("{" + strIO + "}"))
	{
		IOtogLbl.caption(strIO);
	}
}

void SDRunoPlugin_TemplateATUDialog::SaveBtn_clicked()
{
	m_parent.SendSerialMsg("{s}");
	lIncLbl.caption("0");
	cIncLbl.caption("0");
}

void SDRunoPlugin_TemplateATUDialog::CancelBtn_clicked()
{
	m_parent.SendSerialMsg("{f}");
	lIncLbl.caption("0");
	cIncLbl.caption("0");
	IOtogLbl.caption("o");
}

void SDRunoPlugin_TemplateATUDialog::QueryBtn_clicked()
{
	m_parent.SendSerialMsg("{?}");
}

void SDRunoPlugin_TemplateATUDialog::SaveLocation()
{
	nana::point position = this->pos();
	if (position.x >= 0 && position.y >= 0)
	{
		m_controller.SetConfigurationKey("TXLink.Xsettings", std::to_string(position.x));
		m_controller.SetConfigurationKey("TXLink.Ysettings", std::to_string(position.y));
	}

}



// =====================================================================================
//  Auto-tune
//
//  Sequence for every reading: carrier off -> set ATU relays -> settle -> carrier on ->
//  wait for two fresh SWR readings from the TX -> report to the tuning engine.
//  The first reading also sets the test power: the TX level is adjusted (while
//  transmitting) until the FWD reading is near the "Tune pwr" target, never above the
//  user's own TX level. At the end the TX level and TX mode are restored and the best
//  setting found is left in the ATU. Press Save to store it in the ATU's current bank.
// =====================================================================================

long SDRunoPlugin_TemplateATUDialog::ElapsedMs() const
{
	return (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_stateStart).count();
}

void SDRunoPlugin_TemplateATUDialog::Status(const std::string& msg)
{
	StatusLbl.caption(msg);
	Log("status: " + msg);
}

void SDRunoPlugin_TemplateATUDialog::LogOpen()
{
	if (m_logFile.is_open()) m_logFile.close();
	const char* up = std::getenv("USERPROFILE");
	std::string base = up ? std::string(up) : std::string(".");
	m_logFile.open(base + "\\Documents\\TXLink_ATU_autotune.log", std::ios::app);
	if (!m_logFile.is_open()) m_logFile.open(base + "\\TXLink_ATU_autotune.log", std::ios::app);
	SYSTEMTIME t; GetLocalTime(&t);
	char buf[64];
	snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	Log(std::string("==== auto-tune ") + buf + " ====");
}

void SDRunoPlugin_TemplateATUDialog::Log(const std::string& line)
{
	long long ms = 0;
	if (m_aState != AutoState::Idle)
		ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_tuneStart).count();
	std::ostringstream os; os << std::setw(6) << ms << " ms  " << line;
	std::cout << "ATU auto " << os.str() << std::endl;
	if (m_logFile.is_open()) { m_logFile << os.str() << "\n"; m_logFile.flush(); }
}

void SDRunoPlugin_TemplateATUDialog::Send(const std::string& cmd)
{
	m_parent.SendSerialMsg(cmd);
	Log("tx> " + cmd);
}

void SDRunoPlugin_TemplateATUDialog::DrainTXtext()
{
	std::string line;
	while (m_parent.PopTextLine(line))
	{
		Log("TX< " + line);
		if (line.find("TX TRIP") != std::string::npos) m_tripLine = line;
	}
}

double SDRunoPlugin_TemplateATUDialog::GetTargetPower()
{
	double v = 0;
	try { v = std::stod(PwrTb.caption()); }
	catch (...) { v = 0; }
	if (v <= 0) v = DefaultTuneW;
	if (v > MaxTuneFwdW) v = MaxTuneFwdW;		//stay under the ESP tune guard's forward limit
	return v;
}

std::string SDRunoPlugin_TemplateATUDialog::BandKey(double freqHz)
{
	return std::to_string((int)(freqHz / 1e6));		//7, 10, 14, 18, 21, 24, 28, 50
}

bool SDRunoPlugin_TemplateATUDialog::LoadStart(double freqHz, atu::Setting& s)
{
	// 1) last successful auto-tune on this band
	std::string tmp;
	m_controller.GetConfigurationKey("TXLink.ATUauto." + BandKey(freqHz), tmp);
	if (!tmp.empty())
	{
		char t = tmp[0]; long L = -1, C = -1;
		try
		{
			size_t p1 = tmp.find(','), p2 = tmp.find(',', p1 + 1);
			if (p1 != std::string::npos && p2 != std::string::npos)
			{
				L = std::stol(tmp.substr(p1 + 1, p2 - p1 - 1));
				C = std::stol(tmp.substr(p2 + 1));
			}
		}
		catch (...) { L = -1; C = -1; }
		if ((t == 'S' || t == 'L') && L >= 0 && C >= 0)
		{
			m_startStored = true;
			Log("start from stored TXLink.ATUauto." + BandKey(freqHz) + " = " + tmp);
			s.topo = (t == 'S') ? atu::Topology::S : atu::Topology::L;
			s.lCode = m_bank.CodeFromLval(L);
			s.cCode = m_bank.CodeFromCval(C);
			return true;
		}
	}

	// 2) built-in seeds from the winter-dry antenna sweep (FT8 frequencies, 74 cm pigtail)
	struct Seed { int mhz; atu::Topology t; long L, C; };
	static const Seed seeds[] = {
		{ 7, atu::Topology::S, 3931, 462 }, { 10, atu::Topology::S, 583, 533 }, { 14, atu::Topology::S, 857, 0 },
		{ 18, atu::Topology::L, 740, 41 },  { 21, atu::Topology::S, 261, 380 }, { 24, atu::Topology::L, 340, 92 },
		{ 28, atu::Topology::S, 126, 163 }, { 50, atu::Topology::L, 18, 51 } };
	int mhz = (int)(freqHz / 1e6);
	for (const auto& sd : seeds)
	{
		if (sd.mhz == mhz)
		{
			s.topo = sd.t; s.lCode = m_bank.CodeFromLval(sd.L); s.cCode = m_bank.CodeFromCval(sd.C);
			return true;
		}
	}

	// 3) unknown band: start near bypass (the engine switches to neutral probes if far off)
	s = atu::Setting{ atu::Topology::S, 0, 0 };
	return false;
}

void SDRunoPlugin_TemplateATUDialog::SaveResult(double freqHz, const atu::Setting& s)
{
	std::string v = std::string(s.topo == atu::Topology::S ? "S" : "L") + "," +
		std::to_string(m_bank.LvalFromCode(s.lCode)) + "," + std::to_string(m_bank.CvalFromCode(s.cCode));
	m_controller.SetConfigurationKey("TXLink.ATUauto." + BandKey(freqHz), v);
}

void SDRunoPlugin_TemplateATUDialog::SendSetting(const atu::Setting& s)
{
	// ATU commands (lower case, ignored by the TX): {i} = C on TX side (S), {o} = C on antenna side (L),
	// {lNNN} / {cNNN} = L and C as sums of the stage values (no residual) - same units as the ATU tables.
	std::string io = (s.topo == atu::Topology::S) ? "i" : "o";
	std::string msg = "{" + io + "}{l" + std::to_string(m_bank.LvalFromCode(s.lCode)) + "}{c" +
		std::to_string(m_bank.CvalFromCode(s.cCode)) + "}";
	Send(msg);
	IOtogLbl.caption(io);
}

void SDRunoPlugin_TemplateATUDialog::CarrierOn()
{
	Send(TUNE_ON_CMD);
	m_carrierOn = true;
}

void SDRunoPlugin_TemplateATUDialog::CarrierOff()
{
	Send(TUNE_OFF_CMD);
	m_carrierOn = false;
}

void SDRunoPlugin_TemplateATUDialog::AutoBtn_clicked()
{
	if (m_aState == AutoState::Finishing) return;
	if (m_aState != AutoState::Idle)
	{
		AutoStop("stopped", true);
		return;
	}

	if (!m_parent.IsSerialConnected()) { Status("TX serial port not connected"); return; }
	if (m_parent.StandbyMode) { Status("TX is in standby - set TX on first"); return; }

	// The ESP takes the RF drive from {P} when the ext PA is on ({Q1}), else from {L}; only that one is changed.
	// With the ext PA, {L} is left alone: its sign also decides whether the ext PA's PTT line is keyed.
	m_useExtPA = m_parent.IsExtPAselected();
	m_userLevelStr = m_useExtPA ? m_parent.GetPAlevelStr() : m_parent.GetTXlevelStr();
	try { m_userLevel = std::stod(m_userLevelStr); }
	catch (...) { m_userLevel = 0; }
	m_levelSign = (m_userLevel < 0 && !m_useExtPA) ? -1 : 1;
	m_userLevel = std::fabs(m_userLevel);
	if (m_userLevel < 1)
	{
		Status(m_useExtPA ? "Ext PA drive % is 0 - set the PA drive to tune via QRO"
			: "TX level is 0 and QRO is off - tick QRO to tune via the ext PA");
		return;
	}
	if (m_useExtPA)
	{
		// ESP: ExtPAout (the PA's PTT) only follows TXout while L >= 0
		double l = 0;
		try { l = std::stod(m_parent.GetTXlevelStr()); }
		catch (...) { l = 0; }
		if (l < 0) { Status("TX level is negative: the ext PA would not be keyed"); return; }
	}

	m_controller.SetConfigurationKey("TXLink.ATUtuneW", PwrTb.caption());

	m_freqHz = m_parent.CurrentTXfreq;
	m_tuneStart = std::chrono::steady_clock::now();
	LogOpen();
	m_parent.SetTextCapture(true);
	atu::Setting start;
	m_startStored = false;
	m_prevFwd = -1;
	bool known = LoadStart(m_freqHz, start);
	{
		std::ostringstream os;
		os << "freq " << std::fixed << std::setprecision(0) << m_freqHz << " Hz, path " << (m_useExtPA ? "ext PA {P}" : "local {L}")
			<< " user level " << m_userLevelStr << ", target " << std::setprecision(1) << GetTargetPower() << " W, start "
			<< (start.topo == atu::Topology::S ? "S" : "L") << " L" << m_bank.LvalFromCode(start.lCode) << " C"
			<< m_bank.CvalFromCode(start.cCode) << (known ? " (stored/seed)" : " (bypass)");
		Log(os.str());
	}
	m_tuner.Start(m_freqHz, start);
	m_tuner.Next(m_curSetting);

	// start very low (5% of the user's level, i.e. 0.25% of the power) and work up to the target
	m_level = (std::max)(1.0, std::floor(m_userLevel * 0.05));
	m_powerIter = 0;
	m_powerDone = false;
	m_revBumps = 0;
	m_tripLine.clear();
	m_fwdRecheck = false;

	Send(TUNE_MODE_CMD + TUNE_GUARD_ON);		//guard needs JTTY mode first
	SendLevel((int)m_level);
	SendSetting(m_curSetting);

	AutoBtn.caption("Stop");
	m_stateStart = std::chrono::steady_clock::now();
	m_aState = AutoState::Relays;
	Status("setting test power...");
}

void SDRunoPlugin_TemplateATUDialog::SendLevel(int pct)
{
	if (m_useExtPA) Send("{P" + std::to_string(pct) + "}");
	else Send("{L" + std::to_string(m_levelSign * pct) + "}");
}

void SDRunoPlugin_TemplateATUDialog::RestoreLevel()
{
	Send((m_useExtPA ? "{P" : "{L") + m_userLevelStr + "}");
}

void SDRunoPlugin_TemplateATUDialog::AutoStop(const std::string& why, bool applyBest)
{
	// carrier off now; relays are only switched once it has stopped (AutoFinish)
	CarrierOff();
	m_finishWhy = why;
	m_finishApply = applyBest;
	m_stateStart = std::chrono::steady_clock::now();
	m_aState = AutoState::Finishing;
	AutoBtn.caption("...");
}

void SDRunoPlugin_TemplateATUDialog::AutoFinish()
{
	DrainTXtext();
	if (m_finishWhy.rfind("TX went to standby", 0) == 0 && !m_tripLine.empty()) m_finishWhy = m_tripLine;
	Send(TUNE_GUARD_OFF);						//normal 3:1 SWR trip back (the {M} below also ends it)
	RestoreLevel();												//restore user's TX / ext PA level
	m_parent.RestoreTXmode();

	std::ostringstream os;
	os << m_finishWhy;
	if (m_finishApply && m_tuner.ReadingCount() > 0)
	{
		// leave the best measured setting in the ATU
		atu::Setting b = m_tuner.Result();
		SendSetting(b);
		os << std::fixed << std::setprecision(2) << " - SWR " << m_tuner.ResultSWR()
			<< " " << (b.topo == atu::Topology::S ? "S" : "L") << " L" << m_bank.LvalFromCode(b.lCode)
			<< " C" << m_bank.CvalFromCode(b.cCode) << " (" << m_tuner.ReadingCount() << ")";
		if (m_tuner.GetState() == atu::AutoTuner::State::Done || m_tuner.ResultSWR() < 1.5)
		{
			SaveResult(m_freqHz, b);
			os << " - Save to store";
		}
	}
	DrainTXtext();
	{
		std::istringstream es(m_tuner.Log());
		std::string l;
		while (std::getline(es, l)) Log("engine: " + l);
	}
	Status(os.str());
	m_parent.SetTextCapture(false);
	m_aState = AutoState::Idle;
	AutoBtn.caption("Auto");
}

void SDRunoPlugin_TemplateATUDialog::AutoTick()
{
	if (m_aState == AutoState::Idle) return;

	if (m_aState == AutoState::Finishing)
	{
		// after a trip the reason line follows {D} by a few ms: give it time to arrive for the log
		if (ElapsedMs() >= (m_parent.StandbyMode ? 400 : RFoffSettleMs)) AutoFinish();
		return;
	}

	auto totalMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_tuneStart).count();
	if (totalMs > MaxTuneMs) { AutoStop("time limit", true); return; }
	DrainTXtext();
	if (m_parent.StandbyMode)
	{
		DrainTXtext();
		AutoStop(m_tripLine.empty() ? "TX went to standby (no trip reason seen - see log)" : m_tripLine, true);
		return;
	}

	switch (m_aState)
	{
	case AutoState::RFoff:					// carrier is off, wait before switching relays
		if (ElapsedMs() >= RFoffSettleMs)
		{
			SendSetting(m_curSetting);
			m_stateStart = std::chrono::steady_clock::now();
			m_aState = AutoState::Relays;
		}
		break;

	case AutoState::Relays:					// relays switching
		if (ElapsedMs() >= RelaySettleMs)
		{
			m_countAtOn = m_parent.GetSWRcount();
			m_prevFwd = -1;
			CarrierOn();
			m_stateStart = std::chrono::steady_clock::now();
			m_aState = AutoState::WaitReading;
		}
		break;

	case AutoState::WaitReading:
	{
		if (ElapsedMs() > ReadingTimeoutMs)
		{
			AutoStop(m_prevFwd >= 0 && m_prevFwd <= IdleFwdW ? "no carrier: FWD stayed at the idle reading" : "no steady SWR reading from TX", true);
			return;
		}
		if (ElapsedMs() < MinOnMs || m_parent.GetSWRcount() < m_countAtOn + 2) return;	// want a reading taken with carrier fully on

		double fwd = m_parent.GetLastFWD();
		double rev = m_parent.GetLastREF();
		double swrTX = m_parent.GetLastSWR();
		double target = GetTargetPower();

		// Wait for a steady carrier: the ESP averages over 250 ms, so the first report after {X1} can still hold
		// carrier-off time (seen as F 0.2 / R 0.03). Once the power is set, FWD at idle means "not on yet"; any
		// time, two consecutive reports must agree within 15%.
		{
			bool idle = (fwd <= IdleFwdW);
			bool steady = (m_prevFwd >= 0) && std::fabs(fwd - m_prevFwd) <= (std::max)(SteadyFrac * (std::max)(fwd, m_prevFwd), 0.15);	// FWD has 0.1 W steps
			if ((m_powerDone && idle) || (!steady && !(idle && !m_powerDone && m_prevFwd >= 0 && m_prevFwd <= IdleFwdW)))
			{
				std::ostringstream os; os << "wait: F " << fwd << " R " << rev << (idle ? " (idle)" : " (settling)");
				Log(os.str());
				m_prevFwd = fwd;
				m_countAtOn = m_parent.GetSWRcount() - 1;		// next single new report is enough
				return;
			}
		}
		m_prevFwd = -1;
		{
			std::ostringstream os;
			os << "read: F " << fwd << " R " << rev << " S " << swrTX << "  level " << (int)m_level << "%"
				<< (m_powerDone ? "" : " (setting power)") << "  setting " << (m_curSetting.topo == atu::Topology::S ? "S" : "L")
				<< " L" << m_bank.LvalFromCode(m_curSetting.lCode) << " C" << m_bank.CvalFromCode(m_curSetting.cCode);
			Log(os.str());
		}

		if (!m_powerDone)
		{
			// set the test power while transmitting (level is amplitude %, power ~ level^2)
			double newLevel = m_level;
			if (fwd <= 0.02 * target) newLevel = m_level * 2.0;
			else
			{
				double ratio = target / fwd;
				if (std::fabs(ratio - 1.0) < 0.3 && fwd <= MaxTuneFwdW) m_powerDone = true;
				else newLevel = m_level * std::sqrt(ratio);
			}
			newLevel = (std::min)(newLevel, m_level * MaxLevelStep + 1.0);		//small steps: ext PA gain is not linear
			newLevel = std::floor((std::min)((std::max)(newLevel, 1.0), m_userLevel));
			if ((newLevel == m_level || m_powerIter >= 6) && fwd <= MaxTuneFwdW) m_powerDone = true;
			if (m_powerIter >= 8) { AutoStop("could not set the test power", false); return; }

			if (!m_powerDone)
			{
				m_level = newLevel;
				m_powerIter++;
				SendLevel((int)m_level);
				m_prevFwd = -1;
				m_countAtOn = m_parent.GetSWRcount();
				m_stateStart = std::chrono::steady_clock::now();
				std::ostringstream os; os << "test power: " << (m_useExtPA ? "PA drive " : "level ") << (int)m_level << "%, FWD " << fwd;
				Status(os.str());
				return;
			}
			if (fwd <= 0.02 * target) { AutoStop("no forward power", false); return; }
			m_achievedFwd = fwd;					// what we actually got: later readings are checked against this
		}

		if (m_fwdRecheck) { m_achievedFwd = fwd; m_fwdRecheck = false; }

		// a big drop in forward power means the TX folded back or stopped: don't trust the reading
		if (fwd < 0.1 * m_achievedFwd) { AutoStop("forward power dropped", true); return; }

		// REV too small to read: raise the power in small steps (re-reading each time) towards 60% of the limit
		bool revLow = (rev < RevFloorW);
		bool canRaise = (fwd < 0.6 * MaxTuneFwdW && m_level < m_userLevel && m_revBumps < 5);
		if (revLow && canRaise)
		{
			double newLevel = (std::min)(m_level * std::sqrt(0.6 * MaxTuneFwdW / (std::max)(fwd, 0.1)), m_level * MaxLevelStep + 1.0);
			newLevel = std::floor((std::min)(newLevel, m_userLevel));
			if (newLevel > m_level)
			{
				m_revBumps++;
				m_level = newLevel;
				SendLevel((int)m_level);
				m_fwdRecheck = true;
				m_prevFwd = -1;
				m_countAtOn = m_parent.GetSWRcount();
				m_stateStart = std::chrono::steady_clock::now();
				std::ostringstream os; os << "REV below " << RevFloorW << " W - raising test power, FWD " << fwd;
				Status(os.str());
				return;
			}
		}

		// SWR from FWD and REV (REV has 0.01 W steps; the TX's own SWR field only 0.1). A REV below the floor is
		// taken as the floor: the result is then a "no worse than" figure, never a false 1.0.
		double swr;
		if (fwd > 0.1)
		{
			double g = std::sqrt((std::max)(rev, revLow ? RevFloorW : 0.0) / fwd);
			swr = (g >= 0.995) ? 99.0 : (1.0 + g) / (1.0 - g);
		}
		else swr = (swrTX < 1.0) ? 99.0 : swrTX;		// TX reports 0 when reflected >= forward

		if (m_startStored && m_tuner.ReadingCount() == 0 && swr > 3.0)
		{
			// the stored result for this band is far off (e.g. saved while the TX frequency was on another band):
			// forget it so the next tune starts from the built-in seed
			m_controller.SetConfigurationKey("TXLink.ATUauto." + BandKey(m_freqHz), "");
			Log("stored start is far off (SWR > 3): cleared TXLink.ATUauto." + BandKey(m_freqHz));
			m_startStored = false;
		}

		m_tuner.Report(swr);
		{
			std::ostringstream os;
			os << std::fixed << std::setprecision(2) << "#" << m_tuner.ReadingCount() << " SWR " << (revLow ? "<=" : "") << swr
				<< "  (F " << std::setprecision(1) << fwd << " R " << std::setprecision(2) << rev << ")  best " << m_tuner.ResultSWR();
			Status(os.str());
		}

		// REV unreadable even at the raised power: the bridge cannot tell this setting from a better one, so a
		// further search would only chase noise. Stop here with this setting (it is the best reported).
		if (revLow)
		{
			std::ostringstream os; os << "done: REV below the bridge floor at " << std::fixed << std::setprecision(1) << fwd << " W";
			AutoStop(os.str(), true);
			return;
		}

		// forward power moves with the match: keep it under the tune guard's forward limit
		if (fwd > MaxTuneFwdW && m_level > 1)
		{
			m_level = (std::max)(1.0, std::floor(m_level * 0.85));
			SendLevel((int)m_level);
		}

		atu::Setting next;
		if (m_tuner.Next(next))
		{
			m_curSetting = next;
			CarrierOff();
			m_stateStart = std::chrono::steady_clock::now();
			m_aState = AutoState::RFoff;
		}
		else
		{
			AutoStop(m_tuner.GetState() == atu::AutoTuner::State::Done ? "done" : "best found", true);
		}
		break;
	}

	default:
		break;
	}
}
