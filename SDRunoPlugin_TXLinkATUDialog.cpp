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
#include <cstdlib>
#include <cstring>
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
	m_parent.SetAtuTuneActive(false);
	AtuClose();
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
			//closing mid-tune: carrier off, guard off, restore level. Relays stay where they are (RF is off).
			CarrierOff();
			Send(TUNE_GUARD_OFF);
			RestoreLevel();
			m_parent.SetAtuTuneActive(false);
			m_parent.SetTextCapture(false);
			m_aState = AutoState::Idle;
		}
		AtuClose();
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
		PwrTb.caption(tmp.empty() ? "7" : tmp);		//Tune W = polish power, W (search = /2.3, guard = x1.5, max 13 W)
	}
	PwrTb.multi_lines(false);

	StatusLbl.caption("");
	StatusLbl.bgcolor(nana::colors::black);
	StatusLbl.fgcolor(nana::colors::white);

	AtuTb.editable(false);
	AtuTb.multi_lines(true);
	AtuTb.line_wrapped(false);
	AtuTb.typeface(nana::paint::font("Consolas", 8.5));
	AtuTb.bgcolor(nana::colors::black);
	AtuTb.fgcolor(nana::colors::light_green);
	{
		std::string tmp;
		m_controller.GetConfigurationKey("TXLink.ATUcom", tmp);
		if (tmp.empty()) { tmp = "COM16"; m_controller.SetConfigurationKey("TXLink.ATUcom", tmp); }
		m_atuCom = tmp;
	}
	AtuOpen();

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
//  The test carrier is the ESP's tune carrier {O1,<offset>} / {O0}: a steady carrier at dial + offset in
//  the current TX mode (the mode is not changed). The first reading also sets the test power: the PA drive
//  is adjusted (while transmitting) towards the search power, never above the user's own drive %.
//  At the end the drive is restored and the best setting found is left in the ATU. Press Save to store
//  it in the ATU's current bank.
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
		size_t g = line.find("tune guard ON");
		if (g != std::string::npos)
		{
			m_guardConfirmed = true;
			m_guardExtPA = line.find("ext PA ON") != std::string::npos;
			size_t f = line.find("FWD > ", g);
			if (f != std::string::npos)
			{
				double applied = std::strtod(line.c_str() + f + 6, nullptr);
				if (applied > 0 && applied < m_guardW - 0.05)
				{
					SetPowers(applied);		// TX clamped the limit: scale the test powers to it
					std::ostringstream os; os << "TX guard limit " << applied << " W: polish " << m_polishW << " W, search " << m_searchW << " W";
					Log(os.str());
				}
			}
		}
	}
}

double SDRunoPlugin_TemplateATUDialog::GetTargetPower()
{
	return m_searchW;							//search target; SetPowers() derives it from Tune W
}

void SDRunoPlugin_TemplateATUDialog::SetPowers(double guardW)
{
	m_guardW = (std::min)(guardW, GuardCeilW);
	m_polishW = m_guardW / 1.5;
	m_searchW = m_polishW / 2.3;
	MaxTuneFwdW = m_searchW * 1.5;
	// engine target = the best SWR the bridge can see at the polish power (REV at the floor), plus a little:
	// Tune W 7 -> 1.17, 10 -> 1.15, 13 -> 1.13. Lower would never be met and every tune would use all its readings.
	double g = std::sqrt(RevFloorW / m_polishW);
	m_tuner.TargetSWR = (std::max)(1.08, (1.0 + g) / (1.0 - g) + 0.01);
}

std::string SDRunoPlugin_TemplateATUDialog::BandKey(double freqHz)
{
	return std::to_string((int)(freqHz / 1e6));		//7, 10, 14, 18, 21, 24, 28, 50
}

bool SDRunoPlugin_TemplateATUDialog::LoadStart(double freqHz, atu::Setting& s)
{
	// The ATU's own "Live now" reply is the normal start (AutoBegin). These seeds are only for when it can't be
	// read (port not open, no reply, ATU on another band).
	// 1) built-in seeds from the winter-dry antenna sweep (FT8 frequencies, 74 cm pigtail)
	struct Seed { int mhz; atu::Topology t; long L, C; };
	static const Seed seeds[] = {
		{ 7, atu::Topology::S, 3554, 398 }, { 10, atu::Topology::S, 583, 533 }, { 14, atu::Topology::S, 857, 0 },
		{ 18, atu::Topology::L, 857, 18 },  { 21, atu::Topology::S, 261, 380 }, { 24, atu::Topology::L, 340, 92 },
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

	// 2) unknown band: start near bypass (the engine switches to neutral probes if far off)
	s = atu::Setting{ atu::Topology::S, 0, 0 };
	return false;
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
	Send(TuneOnCmd());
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
	if (!m_useExtPA) { Status("Ext PA (QRO) is not enabled - tick QRO first"); return; }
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
	{
		double w = 0;
		try { w = std::stod(PwrTb.caption()); }
		catch (...) { w = 0; }
		if (w <= 0) w = DefaultTuneW;
		SetPowers(1.5 * w);						// Tune W is the polish power
	}

	// tune on the frequency the selected mode transmits on: dial + WSJT-X DF in digital modes, the dial otherwise
	m_tuneDF = m_parent.ModeTxOffsetHz();
	m_freqHz = m_parent.CurrentTXfreq + m_tuneDF;
	m_tuneStart = std::chrono::steady_clock::now();
	LogOpen();
	m_parent.SetTextCapture(true);
	m_parent.SetAtuTuneActive(true);
	AutoBtn.caption("Stop");
	if (m_atuH != INVALID_HANDLE_VALUE)
	{
		// ask the ATU where it is: {?} goes via the ESP, the reply comes back on the ATU's own USB port
		m_liveValid = false;
		Send("{?}");
		m_stateStart = std::chrono::steady_clock::now();
		m_aState = AutoState::QueryATU;
		Status("reading the ATU setting...");
		return;
	}
	AutoBegin(false);
}

void SDRunoPlugin_TemplateATUDialog::AutoBegin(bool useLive)
{
	atu::Setting start;
	m_prevFwd = -1;
	bool known;
	const char* src;
	m_tuner.ClearAlternative();
	if (useLive && BandKey((double)m_liveF) == BandKey(m_freqHz))
	{
		start = m_live;
		known = true;
		src = " (ATU live)";
		// the band's default (dry) setting as a fallback probe: the engine measures it if every probe around the
		// live start is worse than 3:1 (e.g. 40 m from the very wet setting, below the L cliff)
		atu::Setting seed;
		if (LoadStart(m_freqHz, seed) && !(seed == start))
		{
			m_tuner.SetAlternative(seed);
			Log(std::string("fallback: band default ") + (seed.topo == atu::Topology::S ? "S" : "L") + " L" +
				std::to_string(m_bank.LvalFromCode(seed.lCode)) + " C" + std::to_string(m_bank.CvalFromCode(seed.cCode)));
		}
	}
	else
	{
		if (useLive) Log("ATU live setting is for " + std::to_string(m_liveF) + " Hz, another band: not used");
		known = LoadStart(m_freqHz, start);
		src = known ? " (seed)" : " (bypass)";
	}
	{
		std::ostringstream os;
		os << "freq " << std::fixed << std::setprecision(0) << m_freqHz << " Hz, path " << (m_useExtPA ? "ext PA {P}" : "local {L}")
			<< " (dial + " << m_tuneDF << " Hz), user level " << m_userLevelStr << ", search " << std::setprecision(1) << m_searchW << " W, polish " << m_polishW
			<< " W, guard " << m_guardW << " W, target SWR " << std::setprecision(2) << m_tuner.TargetSWR << ", start "
			<< (start.topo == atu::Topology::S ? "S" : "L") << " L" << m_bank.LvalFromCode(start.lCode) << " C"
			<< m_bank.CvalFromCode(start.cCode) << src;
		Log(os.str());
	}
	m_tuner.Start(m_freqHz, start);
	m_tuner.Next(m_curSetting);

	// start very low (5% of the user's level, i.e. 0.25% of the power) and work up to the target
	m_level = (std::max)(1.0, std::floor(m_userLevel * 0.05));
	{
		// last tune's drive per sqrt(W) on this path: start at half the amplitude (a quarter of the power) it
		// predicts for the target, so a better or worse match than last time cannot overshoot the guard
		std::string tmp;
		m_controller.GetConfigurationKey(std::string("TXLink.ATUtuneLvl.") + (m_useExtPA ? "P" : "L"), tmp);
		double k = 0;
		try { k = tmp.empty() ? 0 : std::stod(tmp); }
		catch (...) { k = 0; }
		if (k > 0) m_level = std::floor((std::min)((std::max)(1.0, 0.5 * k * std::sqrt(GetTargetPower())), m_userLevel));
	}
	m_powerIter = 0;
	m_powerDone = false;
	m_revBumps = 0;
	m_polishPower = false;
	m_searchLevel = 0;
	m_tripLine.clear();
	m_fwdRecheck = false;

	m_guardConfirmed = false;
	m_guardExtPA = false;
	// guard limit rounded UP to whole watts (rounding down made the ESP's reply scale the test powers down)
	Send("{G45," + std::to_string((int)std::ceil(m_guardW - 1e-6)) + "}");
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
			os << " - Save to store";			//the ATU keeps it only after {s} (Save button)
	}
	DrainTXtext();
	{
		std::istringstream es(m_tuner.Log());
		std::string l;
		while (std::getline(es, l)) Log("engine: " + l);
	}
	Status(os.str());
	if (m_atuH != INVALID_HANDLE_VALUE) Send("{?}");		//ATU's own report of where it ended, in the monitor box
	m_parent.SetTextCapture(false);
	m_parent.SetAtuTuneActive(false);
	m_aState = AutoState::Idle;
	AutoBtn.caption("Auto");
}

void SDRunoPlugin_TemplateATUDialog::AutoTick()
{
	AtuPoll();
	if (m_aState == AutoState::Idle) return;

	if (m_aState == AutoState::QueryATU)
	{
		if (m_liveValid) { AutoBegin(true); return; }
		if (ElapsedMs() > 1200) { Log("no \"Live now\" reply from the ATU on " + m_atuCom); AutoBegin(false); }
		return;
	}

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
		if (!m_guardConfirmed)
		{
			if (ElapsedMs() < GuardConfirmMs) break;
			AutoStop("TX did not confirm the tune guard (ESP firmware without {O} / {G<s>,<W>}?)", false);
			return;
		}
		if (m_useExtPA && !m_guardExtPA) { AutoStop("ext PA is OFF in the TX - send {Q1} / tick QRO", false); return; }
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
			// small steps while FWD is still at the idle reading (ext PA gain is not linear at low drive);
			// once FWD reads, up to 1.6x level (~2.5x power) per step
			double step = (fwd > IdleFwdW) ? 1.6 : MaxLevelStep;
			newLevel = (std::min)(newLevel, m_level * step + 1.0);
			newLevel = std::floor((std::min)((std::max)(newLevel, 1.0), m_userLevel));
			if (newLevel == m_level && fwd <= MaxTuneFwdW) m_powerDone = true;		// at the user's level, or as close as 1% steps go
			if (m_powerIter >= 14)
			{
				if (fwd > IdleFwdW && fwd <= MaxTuneFwdW) m_powerDone = true;	// use what we have
				else { AutoStop("could not set the test power", false); return; }
			}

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
			m_searchLevel = m_level;
			if (fwd > IdleFwdW)
			{
				// remember the drive needed (level per sqrt(W)) so the next tune starts near the target
				std::ostringstream ks; ks << (m_level / std::sqrt(fwd));
				m_controller.SetConfigurationKey(std::string("TXLink.ATUtuneLvl.") + (m_useExtPA ? "P" : "L"), ks.str());
			}
			{
				std::ostringstream os; os << "test power set: " << (m_useExtPA ? "PA drive " : "level ") << (int)m_level
					<< "%, FWD " << fwd << " W (target " << target << " W, " << m_powerIter << " steps)";
				Log(os.str());
			}
		}

		if (m_fwdRecheck) { m_achievedFwd = fwd; m_fwdRecheck = false; }

		// a big drop in forward power means the TX folded back or stopped: don't trust the reading
		if (fwd < 0.1 * m_achievedFwd) { AutoStop("forward power dropped", true); return; }

		// REV too small to read = near the match: raise the power in steps (re-reading each time) to the polish level
		bool revLow = (rev <= RevFloorW + 1e-6);
		bool canRaise = (fwd < 0.8 * m_polishW && m_level < m_userLevel && m_revBumps < 6);
		if (revLow && canRaise)
		{
			double newLevel = (std::min)(m_level * std::sqrt(m_polishW / (std::max)(fwd, 0.1)), m_level * 1.6 + 1.0);
			newLevel = std::floor((std::min)(newLevel, m_userLevel));
			if (newLevel > m_level)
			{
				m_revBumps++;
				m_polishPower = true;
				m_level = newLevel;
				SendLevel((int)m_level);
				m_fwdRecheck = true;
				m_prevFwd = -1;
				m_countAtOn = m_parent.GetSWRcount();
				m_stateStart = std::chrono::steady_clock::now();
				std::ostringstream os; os << "near match: polish power, FWD " << fwd << " -> about " << m_polishW << " W";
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

		m_tuner.Report(swr);
		{
			std::ostringstream os;
			os << std::fixed << std::setprecision(2) << "#" << m_tuner.ReadingCount() << " SWR " << (revLow ? "<=" : "") << swr
				<< "  (F " << std::setprecision(1) << fwd << " R " << std::setprecision(2) << rev << ")  best " << m_tuner.ResultSWR();
			Status(os.str());
		}

		// REV unreadable even at the raised power: the bridge cannot tell this setting from a better one, so a
		// further search would only chase noise. Stop here with this setting (it is the best reported).
		if (revLow && (m_polishPower || !canRaise))
		{
			std::ostringstream os; os << "done: REV below the bridge floor at " << std::fixed << std::setprecision(1) << fwd << " W";
			AutoStop(os.str(), true);
			return;
		}

		// forward power moves with the match (up to ~2x at a bad one): if this reading came out well above the
		// target, bring the drive down now so the next setting starts from the target again
		double activeTarget = m_polishPower ? m_polishW : target;
		if (fwd > 1.3 * activeTarget && m_level > 1)
		{
			m_level = (std::max)(1.0, std::floor(m_level * std::sqrt(activeTarget / fwd)));
			SendLevel((int)m_level);
		}
		if (m_polishPower && swr > 2.0)			// polish move went somewhere bad: back to the search drive
		{
			m_polishPower = false;
			m_level = m_searchLevel;
			SendLevel((int)m_level);
			Log("polish reading above 2:1 - back to the search drive");
		}

		atu::Setting next;
		if (m_tuner.Next(next))
		{
			// a jump (topology change or more than 2 codes on L or C) can land on a bad match, where FWD can rise
			// 2-3x: never make one at the polish drive
			// judged on nH / pF, not codes: one code across the L cliff (63 -> 64) is +1708 nH
			double l0 = (double)m_bank.LvalFromCode(m_curSetting.lCode), l1 = (double)m_bank.LvalFromCode(next.lCode);
			double c0 = (double)m_bank.CvalFromCode(m_curSetting.cCode), c1 = (double)m_bank.CvalFromCode(next.cCode);
			bool jump = next.topo != m_curSetting.topo ||
				std::fabs(l1 - l0) > (std::max)(60.0, 0.15 * (std::max)(l0, l1)) ||
				std::fabs(c1 - c0) > (std::max)(30.0, 0.15 * (std::max)(c0, c1));
			if (m_polishPower && jump && m_searchLevel >= 1)
			{
				m_polishPower = false;
				m_level = m_searchLevel;
				SendLevel((int)m_level);
				Log("jump to a new setting - back to the search drive");
			}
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


// ---------------- ATU USB serial monitor (read-only) ----------------
void SDRunoPlugin_TemplateATUDialog::AtuOpen()
{
	AtuClose();
	std::string path = "\\\\.\\" + m_atuCom;
	m_atuH = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (m_atuH == INVALID_HANDLE_VALUE)
	{
		AtuLine(m_atuCom + " not available (" + std::to_string(GetLastError()) + ")");
		return;
	}
	DCB dcb = { 0 };
	dcb.DCBlength = sizeof(dcb);
	if (GetCommState(m_atuH, &dcb))
	{
		dcb.BaudRate = 115200;				// ATU sketch Serial.begin(115200)
		dcb.ByteSize = 8;
		dcb.StopBits = ONESTOPBIT;
		dcb.Parity = NOPARITY;
		dcb.fDtrControl = DTR_CONTROL_DISABLE;	// a Nano resets on a DTR edge: keep DTR/RTS low
		dcb.fRtsControl = RTS_CONTROL_DISABLE;
		dcb.fOutxCtsFlow = FALSE;
		dcb.fOutxDsrFlow = FALSE;
		SetCommState(m_atuH, &dcb);
	}
	COMMTIMEOUTS to = { 0 };
	to.ReadIntervalTimeout = MAXDWORD;			// ReadFile returns at once with whatever is there
	to.ReadTotalTimeoutConstant = 0;
	to.ReadTotalTimeoutMultiplier = 0;
	SetCommTimeouts(m_atuH, &to);
	PurgeComm(m_atuH, PURGE_RXCLEAR);
	AtuLine(m_atuCom + " open");
}

void SDRunoPlugin_TemplateATUDialog::AtuClose()
{
	if (m_atuH != INVALID_HANDLE_VALUE)
	{
		CloseHandle(m_atuH);
		m_atuH = INVALID_HANDLE_VALUE;
	}
}

void SDRunoPlugin_TemplateATUDialog::AtuPoll()
{
	if (m_atuH == INVALID_HANDLE_VALUE) return;
	char buf[512];
	for (int guard = 0; guard < 8; guard++)		// at most 4 KB per tick
	{
		DWORD n = 0;
		if (!ReadFile(m_atuH, buf, sizeof buf, &n, NULL))
		{
			AtuClose();
			AtuLine(m_atuCom + " read failed (" + std::to_string(GetLastError()) + ") - closed");
			return;
		}
		if (n == 0) return;
		for (DWORD i = 0; i < n; i++)
		{
			char ch = buf[i];
			if (ch == '\n') { AtuLine(m_atuPartial); m_atuPartial.clear(); }
			else if (ch != '\r' && m_atuPartial.size() < 300) m_atuPartial += ch;
		}
	}
}

void SDRunoPlugin_TemplateATUDialog::AtuLine(const std::string& line)
{
	m_atuLines.push_back(line);
	while (m_atuLines.size() > AtuShowLines) m_atuLines.pop_front();
	std::string all;
	for (size_t i = 0; i < m_atuLines.size(); i++) { if (i) all += "\n"; all += m_atuLines[i]; }
	AtuTb.caption(all);							// newest line at the bottom, older ones scroll off the top

	if (m_aState != AutoState::Idle) Log("ATU< " + line);

	// The ATU answers every command with its state (TXLink_ATU_Mk2.ino), each line possibly after the echoed command:
	//   {?}f = 28074000
	//   b = 0
	//   L = 111 144            (relay bits, nH)
	//   C = 1111 143 S         (relay bits, pF, S/L)
	// A C line completes it. {p} also prints "Live now: f = 18100000, L = 857, C = 18, L", handled further down.
	{
		auto after = [&](const char* key, size_t& pos) -> bool {
			size_t k = line.find(key);
			if (k == std::string::npos) return false;
			pos = k + std::strlen(key);
			return true;
		};
		size_t q;
		if (line.find("Live now:") == std::string::npos)
		{
			if (after("f = ", q)) { m_atuF = std::strtol(line.c_str() + q, nullptr, 10); return; }
			if (after("L = ", q))
			{
				std::istringstream is(line.substr(q)); std::string bits; long v = -1;
				if (is >> bits >> v) m_atuL = v;
				return;
			}
			if (after("C = ", q))
			{
				std::istringstream is(line.substr(q)); std::string bits, sl; long v = -1;
				if ((is >> bits >> v >> sl) && m_atuL >= 0 && v >= 0 && (sl == "S" || sl == "L"))
				{
					m_live.topo = (sl == "S") ? atu::Topology::S : atu::Topology::L;
					m_live.lCode = m_bank.CodeFromLval(m_atuL);
					m_live.cCode = m_bank.CodeFromCval(v);
					m_liveF = m_atuF;
					m_liveValid = true;
				}
				return;
			}
			return;
		}
	}

	size_t p = line.find("Live now:");
	auto num = [&](const char* key, long& v) -> bool {
		size_t k = line.find(key, p);
		if (k == std::string::npos) return false;
		k = line.find('=', k);
		if (k == std::string::npos) return false;
		char* end = nullptr;
		v = std::strtol(line.c_str() + k + 1, &end, 10);
		return end != line.c_str() + k + 1;
	};
	long f = 0, L = 0, Cv = 0;
	if (!num("f =", f) || !num("L =", L) || !num("C =", Cv)) return;
	size_t last = line.find_last_not_of(" \t");
	if (last == std::string::npos) return;
	char t = line[last];
	if (t != 'S' && t != 'L') return;
	m_live.topo = (t == 'S') ? atu::Topology::S : atu::Topology::L;
	m_live.lCode = m_bank.CodeFromLval(L);
	m_live.cCode = m_bank.CodeFromCval(Cv);
	m_liveF = f;
	m_liveValid = true;
}
