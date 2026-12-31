#pragma once
// ATU_AutoTune - model-based auto-tune engine for the TXLink ATU Mk2 L-network.
//
// Pure C++ (no nana / Windows), so it can be unit tested on its own.
//
// How it works
//   1. Measure |Gamma| (from the SWR reading) at a known start setting.
//   2. Take three probe readings with L and C stepped ~25%.
//   3. Fit the antenna impedance that best explains all readings so far
//      (the ATU network is modelled from the measured stage values).
//   4. Jump to the setting the fit predicts is best (both topologies, all 128x128
//      relay codes), measure, refit with every new reading (up to MaxJumps).
//   5. Polish with +/-1 code steps on L and C.
//   Typical: 9-16 readings. Stops early when SWR < TargetSWR.
//
// The caller owns all timing / RF control: ask Next() for the setting to apply,
// apply it, measure, then call Report() with the SWR. Repeat until Next() returns
// Done or Failed, then apply Result().

#include <array>
#include <vector>
#include <complex>
#include <string>

namespace atu {

	enum class Topology { S, L };		// S: C on TX (source) side = ATU "{i}".  L: C on antenna side = ATU "{o}"

	struct Setting
	{
		Topology topo = Topology::S;
		int lCode = 0;					// 0..127 relay bit pattern, MSB = largest stage (same as ATU bCurL)
		int cCode = 0;					// 0..127
		bool operator==(const Setting& o) const { return topo == o.topo && lCode == o.lCode && cCode == o.cCode; }
	};

	// Stage values exactly as in the ATU sketch (largest first), residuals added separately.
	struct BankModel
	{
		std::array<long, 7> Lvalues{ 2971, 638, 322, 159, 84, 42, 18 };	// nH, minus residual
		long Lresidual = 79;												// nH
		std::array<long, 7> Cvalues{ 675, 329, 163, 74, 41, 18, 10 };		// pF, minus residual
		long Cresidual = 34;												// pF

		long LvalFromCode(int code) const;	// sum of selected stages (ATU "Lval", no residual)
		long CvalFromCode(int code) const;
		double Lhenry(int code) const { return (LvalFromCode(code) + Lresidual) * 1e-9; }
		double Cfarad(int code) const { return (CvalFromCode(code) + Cresidual) * 1e-12; }
		int CodeFromLval(long nH) const;		// same greedy rule as the ATU SetL()
		int CodeFromCval(long pF) const;
	};

	struct Reading { Setting s; double gamma; };

	class AutoTuner
	{
	public:
		enum class State { Idle, Measuring, Done, Failed };

		// tuning parameters
		double TargetSWR = 1.2;
		int    MaxReadings = 16;
		int    MaxJumps = 6;
		double FarOffSWR = 10.0;			// start reading above this -> use neutral probes near bypass
		// L bank "cliff": the top stage (2971 nH) is far bigger than all the others together (1263 nH), so one code
		// step from 63 to 64 jumps 1708 nH. Probes and polish steps never cross it; only a model jump may.
		bool BigLStep(int c1, int c2) const;
		// Optional, before Start(): another setting known to suit this band (the plugin's seed, i.e. the dry
		// default). If the probes around the start are all worse than 3:1, it is measured before the first jump.
		void SetAlternative(const Setting& s) { m_alt = s; m_hasAlt = true; }
		void ClearAlternative() { m_hasAlt = false; }
		double Z0 = 50.0;

		explicit AutoTuner(const BankModel& model = BankModel()) : m_model(model) {}

		void   Start(double freqHz, const Setting& start);
		State  GetState() const { return m_state; }
		bool   Next(Setting& s) const;					// setting to apply and measure now (true while Measuring)
		void   Report(double swr);					// SWR measured at the setting returned by Next()
		void   Abort() { if (m_state == State::Measuring) m_state = State::Failed; }

		Setting Result() const { return m_best.s; }		// best setting actually measured
		double  ResultSWR() const { return GammaToSWR(m_best.gamma); }
		int     ReadingCount() const { return (int)m_hist.size(); }
		std::complex<double> FittedZ() const { return m_zFit; }
		double  FittedLscale() const { return m_kL; }
		std::string Log() const { return m_log; }

		// model helpers (public for testing)
		std::complex<double> InputZ(const std::complex<double>& zAnt, const Setting& s) const;
		double PredictGamma(const std::complex<double>& zAnt, const Setting& s) const;
		// side: -1 any L, 0 only below the L cliff (codes 0-63), 1 only above it (64-127)
		Setting BestFor(const std::complex<double>& zAnt, double* gammaOut = nullptr, int side = -1) const;

		static double SWRtoGamma(double swr);
		static double GammaToSWR(double g);

	private:
		enum class Phase { Probe, Jump, Polish };

		void   PlanNext();
		void   Finish(bool ok);
		std::complex<double> Fit() const;
		std::complex<double> Refine(double u, double v) const;	// returns antenna Gamma
		double FitCost(double u, double v) const;
		bool   AlreadyMeasured(const Setting& s) const;

		BankModel m_model;
		double m_freq = 7.0e6;
		State  m_state = State::Idle;
		Phase  m_phase = Phase::Probe;
		std::vector<Reading> m_hist;
		std::vector<Setting> m_queue;		// planned settings still to measure
		Setting m_pending;
		Reading m_best;
		int    m_jumps = 0;
		bool   m_triedOtherSide = false;		// one jump forced across the L cliff when stuck on one side
		bool   m_hasAlt = false;				// a second known setting for this band (e.g. the dry default)
		Setting m_alt;
		bool   m_altTried = false;
		int    m_polishRound = 0;
		bool   m_polishImproved = false;
		std::complex<double> m_zFit{ 50.0, 0.0 };
		mutable double m_kL = 1.0;			// fitted overall L scale (model correction)
		std::string m_log;
	};

} // namespace atu
