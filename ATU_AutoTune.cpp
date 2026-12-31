#include "ATU_AutoTune.h"

#include <cmath>
#include <algorithm>
#include <sstream>

namespace atu {

	static const double PI = 3.14159265358979323846;

	// ---------------- BankModel ----------------

	long BankModel::LvalFromCode(int code) const
	{
		long sum = 0;
		for (int i = 0; i < 7; i++) if (code & (1 << (6 - i))) sum += Lvalues[i];
		return sum;
	}

	long BankModel::CvalFromCode(int code) const
	{
		long sum = 0;
		for (int i = 0; i < 7; i++) if (code & (1 << (6 - i))) sum += Cvalues[i];
		return sum;
	}

	// Same greedy rule as the ATU sketch SetL()/SetC(), so a stored sum maps back to the same relays
	static int GreedyCode(long v, const std::array<long, 7>& vals)
	{
		int b = 0;
		for (int i = 0; i < 7; i++)
		{
			if (v >= vals[i] || ((i == 6) && (v >= vals[i] / 2)))
			{
				b |= (1 << (6 - i));
				v -= vals[i];
				if (v <= 0) break;
			}
		}
		return b;
	}

	int BankModel::CodeFromLval(long nH) const { return GreedyCode(nH, Lvalues); }
	int BankModel::CodeFromCval(long pF) const { return GreedyCode(pF, Cvalues); }

	// ---------------- helpers ----------------

	double AutoTuner::SWRtoGamma(double swr)
	{
		if (!(swr >= 1.0)) swr = 1.0;
		if (swr > 999.0) swr = 999.0;
		return (swr - 1.0) / (swr + 1.0);
	}

	double AutoTuner::GammaToSWR(double g)
	{
		g = (std::min)((std::max)(g, 0.0), 0.998);
		return (1.0 + g) / (1.0 - g);
	}

	std::complex<double> AutoTuner::InputZ(const std::complex<double>& zAnt, const Setting& s) const
	{
		const std::complex<double> j(0.0, 1.0);
		double w = 2.0 * PI * m_freq;
		std::complex<double> zl = j * (w * m_model.Lhenry(s.lCode) * m_kL);
		std::complex<double> yc = j * (w * m_model.Cfarad(s.cCode));
		if (s.topo == Topology::S)						// series L at antenna, shunt C at TX
			return 1.0 / (1.0 / (zAnt + zl) + yc);
		else											// shunt C at antenna, series L to TX
			return 1.0 / (1.0 / zAnt + yc) + zl;
	}

	double AutoTuner::PredictGamma(const std::complex<double>& zAnt, const Setting& s) const
	{
		std::complex<double> zi = InputZ(zAnt, s);
		return std::abs((zi - Z0) / (zi + Z0));
	}

	Setting AutoTuner::BestFor(const std::complex<double>& zAnt, double* gammaOut, int side) const
	{
		Setting best; double gBest = 9.0;
		for (int t = 0; t < 2; t++)
			for (int l = 0; l < 128; l++)
			{
				if (side >= 0 && ((l >= 64) ? 1 : 0) != side) continue;
				for (int c = 0; c < 128; c++)
				{
					Setting s{ t == 0 ? Topology::S : Topology::L, l, c };
					double g = PredictGamma(zAnt, s);
					if (g < gBest) { gBest = g; best = s; }
				}
			}
		if (gammaOut) *gammaOut = gBest;
		return best;
	}

	bool AutoTuner::AlreadyMeasured(const Setting& s) const
	{
		for (const auto& r : m_hist) if (r.s == s) return true;
		return false;
	}

	// ---------------- fit: antenna Gamma in the unit disk ----------------

	double AutoTuner::FitCost(double u, double v) const
	{
		std::complex<double> g(u, v);
		double a = std::abs(g);
		if (a >= 0.995) return 10.0 + a;
		std::complex<double> z = Z0 * (1.0 + g) / (1.0 - g);
		// Compare in return-loss (dB) terms: near |Gamma| = 1 the raw magnitudes all look
		// alike, while the few readings near a match carry most of the information.
		auto rl = [](double gm) { return -20.0 * std::log10((std::min)((std::max)(gm, 1e-3), 0.999)); };
		double cost = 0.0;
		for (const auto& r : m_hist)
		{
			double d = rl(PredictGamma(z, r.s)) - rl(r.gamma);
			cost += d * d;
		}
		return cost;
	}

	std::complex<double> AutoTuner::Fit() const
	{
		// coarse grid, keep the best few starting points (magnitude-only data can have
		// more than one plausible minimum)
		struct G3 { double c, u, v; };
		std::vector<G3> grid;
		const int N = 25;
		for (int i = 0; i < N; i++)
			for (int k = 0; k < N; k++)
			{
				double u = -0.96 + 1.92 * i / (N - 1), v = -0.96 + 1.92 * k / (N - 1);
				if (u * u + v * v >= 0.98) continue;
				grid.push_back(G3{ FitCost(u, v), u, v });
			}
		std::sort(grid.begin(), grid.end(), [](const G3& a, const G3& b) { return a.c < b.c; });

		double bestF = 1e30; std::complex<double> bestG(0, 0);
		for (size_t n = 0; n < std::min<size_t>(5, grid.size()); n++)
		{
			std::complex<double> gm = Refine(grid[n].u, grid[n].v);
			double f = FitCost(gm.real(), gm.imag());
			if (f < bestF) { bestF = f; bestG = gm; }
		}

		// With enough readings also fit an overall L scale factor: this absorbs errors in the
		// stored stage values (self-resonance, temperature, measurement at another frequency).
		if (m_hist.size() >= 5)
		{
			double kSave = m_kL;
			auto cost3 = [&](const double* x) {
				if (x[2] < 0.85 || x[2] > 1.15) return 1e6;
				m_kL = x[2];
				double c = FitCost(x[0], x[1]) + 2.0 * ((x[2] - 1.0) / 0.1) * ((x[2] - 1.0) / 0.1);
				return c;
			};
			double best[3] = { bestG.real(), bestG.imag(), kSave };
			double bc = cost3(best);
			for (double k0 : {0.92, 1.0, 1.08})
			{
				double sim[4][3] = { {bestG.real(), bestG.imag(), k0}, {bestG.real() + 0.04, bestG.imag(), k0},
					{bestG.real(), bestG.imag() + 0.04, k0}, {bestG.real(), bestG.imag(), k0 + 0.03} };
				double f[4];
				for (int i = 0; i < 4; i++) f[i] = cost3(sim[i]);
				for (int it = 0; it < 400; it++)
				{
					int idx[4] = { 0,1,2,3 };
					std::sort(idx, idx + 4, [&](int a, int b) { return f[a] < f[b]; });
					double ns[4][3], nf[4];
					for (int i = 0; i < 4; i++) { for (int d = 0; d < 3; d++) ns[i][d] = sim[idx[i]][d]; nf[i] = f[idx[i]]; }
					for (int i = 0; i < 4; i++) { for (int d = 0; d < 3; d++) sim[i][d] = ns[i][d]; f[i] = nf[i]; }
					if (f[3] - f[0] < 1e-10) break;
					double c[3] = { 0,0,0 };
					for (int i = 0; i < 3; i++) for (int d = 0; d < 3; d++) c[d] += sim[i][d] / 3.0;
					double r[3], e[3], k[3];
					for (int d = 0; d < 3; d++) r[d] = 2 * c[d] - sim[3][d];
					double fr = cost3(r);
					if (fr < f[0])
					{
						for (int d = 0; d < 3; d++) e[d] = 3 * c[d] - 2 * sim[3][d];
						double fe = cost3(e);
						if (fe < fr) { for (int d = 0; d < 3; d++) sim[3][d] = e[d]; f[3] = fe; }
						else { for (int d = 0; d < 3; d++) sim[3][d] = r[d]; f[3] = fr; }
					}
					else if (fr < f[2]) { for (int d = 0; d < 3; d++) sim[3][d] = r[d]; f[3] = fr; }
					else
					{
						for (int d = 0; d < 3; d++) k[d] = (c[d] + sim[3][d]) / 2;
						double fk = cost3(k);
						if (fk < f[3]) { for (int d = 0; d < 3; d++) sim[3][d] = k[d]; f[3] = fk; }
						else
							for (int i = 1; i < 4; i++) { for (int d = 0; d < 3; d++) sim[i][d] = (sim[i][d] + sim[0][d]) / 2; f[i] = cost3(sim[i]); }
					}
				}
				int b = 0; for (int i = 1; i < 4; i++) if (f[i] < f[b]) b = i;
				if (f[b] < bc) { bc = f[b]; for (int d = 0; d < 3; d++) best[d] = sim[b][d]; }
			}
			m_kL = best[2];
			bestG = std::complex<double>(best[0], best[1]);
		}
		return Z0 * (1.0 + bestG) / (1.0 - bestG);
	}

	std::complex<double> AutoTuner::Refine(double bu, double bv) const
	{
		// Nelder-Mead in 2D
		struct P { double u, v, f; };
		P p[3] = { {bu, bv, 0}, {bu + 0.05, bv, 0}, {bu, bv + 0.05, 0} };
		for (auto& q : p) q.f = FitCost(q.u, q.v);
		for (int it = 0; it < 300; it++)
		{
			std::sort(p, p + 3, [](const P& a, const P& b) { return a.f < b.f; });
			if (std::fabs(p[2].f - p[0].f) < 1e-12 && std::fabs(p[2].u - p[0].u) + std::fabs(p[2].v - p[0].v) < 1e-6) break;
			double cu = (p[0].u + p[1].u) / 2, cv = (p[0].v + p[1].v) / 2;
			P r{ 2 * cu - p[2].u, 2 * cv - p[2].v, 0 }; r.f = FitCost(r.u, r.v);
			if (r.f < p[0].f)
			{
				P e{ 3 * cu - 2 * p[2].u, 3 * cv - 2 * p[2].v, 0 }; e.f = FitCost(e.u, e.v);
				p[2] = (e.f < r.f) ? e : r;
			}
			else if (r.f < p[1].f) { p[2] = r; }
			else
			{
				P c{ (cu + p[2].u) / 2, (cv + p[2].v) / 2, 0 }; c.f = FitCost(c.u, c.v);
				if (c.f < p[2].f) { p[2] = c; }
				else
				{
					for (int m = 1; m < 3; m++)
					{
						p[m].u = (p[m].u + p[0].u) / 2; p[m].v = (p[m].v + p[0].v) / 2;
						p[m].f = FitCost(p[m].u, p[m].v);
					}
				}
			}
		}
		std::sort(p, p + 3, [](const P& a, const P& b) { return a.f < b.f; });
		return std::complex<double>(p[0].u, p[0].v);
	}

	// ---------------- state machine ----------------

	void AutoTuner::Start(double freqHz, const Setting& start)
	{
		m_freq = freqHz;
		m_hist.clear();
		m_queue.clear();
		m_log.clear();
		m_jumps = 0;
		m_triedOtherSide = false;
		m_altTried = false;
		m_polishRound = 0;
		m_polishImproved = false;
		m_best = Reading{ start, 1.0 };
		m_kL = 1.0;
		m_phase = Phase::Probe;
		m_state = State::Measuring;

		// start point, then probes: L up, C up, both down (~25%, at least 8 codes)
		auto up = [](int c) { return (std::min)(127, c + (std::max)(8, c / 4)); };
		auto dn = [](int c) { return (std::max)(0, c - (std::max)(8, c / 4)); };
		// keep L probes on the start's side of the cliff (codes 0-63 = up to 1263 nH, 64-127 = 2971 nH and up)
		const int top = 64;				// first code with the 2971 nH stage (bit 6)
		auto lUp = [&](int c) { int n = up(c); return (c < top && n >= top) ? top - 1 : n; };
		auto lDn = [&](int c) { int n = dn(c); return (c >= top && n < top) ? top : n; };
		m_queue.push_back(start);
		if (lUp(start.lCode) != start.lCode) m_queue.push_back(Setting{ start.topo, lUp(start.lCode), start.cCode });
		else m_queue.push_back(Setting{ start.topo, lDn(start.lCode), start.cCode });
		m_queue.push_back(Setting{ start.topo, start.lCode, up(start.cCode) });
		m_queue.push_back(Setting{ start.topo, lDn(start.lCode), dn(start.cCode) });
		m_pending = m_queue.front();
		m_queue.erase(m_queue.begin());
	}

	bool AutoTuner::Next(Setting& s) const
	{
		if (m_state != State::Measuring) return false;
		s = m_pending;
		return true;
	}

	void AutoTuner::Report(double swr)
	{
		if (m_state != State::Measuring) return;

		double g = SWRtoGamma(swr);
		m_hist.push_back(Reading{ m_pending, g });
		if (m_hist.size() == 1 || g < m_best.gamma) m_best = m_hist.back();

		std::ostringstream os;
		os << "#" << m_hist.size() << " " << (m_pending.topo == Topology::S ? "S" : "L")
			<< " L=" << m_model.LvalFromCode(m_pending.lCode) << " C=" << m_model.CvalFromCode(m_pending.cCode)
			<< " SWR=" << swr << "\n";
		m_log += os.str();

		if (GammaToSWR(g) < TargetSWR) { Finish(true); return; }
		if ((int)m_hist.size() >= MaxReadings) { Finish(GammaToSWR(m_best.gamma) < TargetSWR); return; }

		// Start point far off (e.g. dry setting stored, antenna now soaked): readings out there
		// are dominated by small model errors in the big stages, so probe near "bypass" instead,
		// where the network model is most reliable and the readings pin down the antenna Z.
		if (m_hist.size() == 1 && swr > FarOffSWR)
		{
			m_queue.clear();
			int lSmall = m_model.CodeFromLval(300), cSmall = m_model.CodeFromCval(200);
			m_queue.push_back(Setting{ Topology::S, 0, 0 });
			m_queue.push_back(Setting{ Topology::S, lSmall, 0 });
			m_queue.push_back(Setting{ Topology::S, 0, cSmall });
			m_queue.push_back(Setting{ Topology::L, 0, cSmall });
			m_log += "start far off - neutral probes\n";
		}

		if (m_phase == Phase::Polish)
		{
			if (g < m_best.gamma + 1e-12 && m_hist.back().s == m_best.s) m_polishImproved = true;
		}

		PlanNext();
	}

	void AutoTuner::PlanNext()
	{
		// still have planned probes / polish steps?
		while (!m_queue.empty())
		{
			Setting s = m_queue.front();
			m_queue.erase(m_queue.begin());
			if (!AlreadyMeasured(s)) { m_pending = s; return; }
		}

		if (m_phase == Phase::Probe)
		{
			m_phase = Phase::Jump;
			// probes all poor: measure the alternative (the band's usual setting) before trusting a fit
			if (m_hasAlt && !m_altTried && GammaToSWR(m_best.gamma) > 3.0 && !AlreadyMeasured(m_alt))
			{
				m_altTried = true;
				m_log += "probes all above 3:1 - trying the band's default setting\n";
				m_pending = m_alt;
				return;
			}
		}

		if (m_phase == Phase::Jump)
		{
			if (m_jumps < MaxJumps)
			{
				m_zFit = Fit();
				Setting s = BestFor(m_zFit);
				// Stuck far off with every reading on one side of the L cliff, and the fit keeps us there: readings
				// at SWR 8-10 on one side say little about the other (40 m from S 1263/84 never left the low side).
				// Once, try the fit's best setting on the other side; its reading re-anchors the fit.
				if (!m_triedOtherSide && GammaToSWR(m_best.gamma) > 3.0)
				{
					bool allLow = true, allHigh = true;
					for (const auto& h : m_hist) { if (h.s.lCode >= 64) allLow = false; else allHigh = false; }
					bool sLow = s.lCode < 64;
					if ((allLow && sLow) || (allHigh && !sLow))
					{
						s = BestFor(m_zFit, nullptr, allLow ? 1 : 0);
						m_triedOtherSide = true;
						m_log += "stuck on one side of the L cliff - trying the other side\n";
					}
				}
				std::ostringstream os;
				os << "fit Zant = " << m_zFit.real() << (m_zFit.imag() >= 0 ? "+" : "") << m_zFit.imag() << "j  Lscale " << m_kL << "\n";
				m_log += os.str();
				m_jumps++;
				if (!AlreadyMeasured(s)) { m_pending = s; return; }
			}
			m_phase = Phase::Polish;
			m_polishRound = 0;
		}

		if (m_phase == Phase::Polish)
		{
			if (m_polishRound >= 2 || (m_polishRound > 0 && !m_polishImproved)) { Finish(GammaToSWR(m_best.gamma) < TargetSWR); return; }
			m_polishRound++;
			m_polishImproved = false;
			const Setting& b = m_best.s;
			const int d[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
			for (auto& k : d)
			{
				Setting s{ b.topo, (std::min)(127, (std::max)(0, b.lCode + k[0])), (std::min)(127, (std::max)(0, b.cCode + k[1])) };
				if (BigLStep(b.lCode, s.lCode)) continue;		// one code across the L cliff is not a polish step
				if (!AlreadyMeasured(s)) m_queue.push_back(s);
			}
			if (m_queue.empty()) { Finish(GammaToSWR(m_best.gamma) < TargetSWR); return; }
			m_pending = m_queue.front();
			m_queue.erase(m_queue.begin());
			return;
		}
		Finish(GammaToSWR(m_best.gamma) < TargetSWR);
	}

	bool AutoTuner::BigLStep(int c1, int c2) const
	{
		double a = (double)m_model.LvalFromCode(c1), b = (double)m_model.LvalFromCode(c2);
		return std::fabs(a - b) > (std::max)(200.0, 0.35 * (std::max)(a, b));
	}

	void AutoTuner::Finish(bool ok)
	{
		m_state = ok ? State::Done : State::Failed;
		std::ostringstream os;
		os << (ok ? "done" : "finished above target") << ": best " << (m_best.s.topo == Topology::S ? "S" : "L")
			<< " L=" << m_model.LvalFromCode(m_best.s.lCode) << " C=" << m_model.CvalFromCode(m_best.s.cCode)
			<< " SWR=" << GammaToSWR(m_best.gamma) << " after " << m_hist.size() << " readings\n";
		m_log += os.str();
	}

} // namespace atu
