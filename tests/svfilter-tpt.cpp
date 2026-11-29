#include "SVFilterPlugin.h"
#include "PropertySource.h"
#include "selector-commands.h"
#include "knob-commands.h"
using Spiral::Core::Property;
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fenv.h>
#include <limits>
#include <map>
#include <string>
#include <vector>

static const int GRANULARITY = 10;
static const int RATE = 44100;
static const int BLOCK = 64;

// Frozen copy of the pre-change Chamberlin Execute() body on this branch,
// including the in==0 state wipe.
struct LegacyRef
{
	float Cutoff, Resonance;
	double fc, f, q;
	double m_h, m_b, m_l;

	LegacyRef() :
		Cutoff(0.0f), Resonance(0.0f),
		fc(0.0), f(0.0), q(0.0),
		m_h(0.0), m_b(0.0), m_l(0.0)
	{}

	void Clear()
	{
		m_h = m_b = m_l = 0.0;
	}

	void Process(int bufsize, float sr, const float *in, const float *cvCut, const float *cvRes,
	             float *out[5])
	{
		const double PI = 3.141592654;
		for (int n=0; n<bufsize; n++)
		{
			if (n%GRANULARITY==0)
			{
				fc = 4000.0f*(Cutoff+(cvCut?cvCut[n]:0.0f));
				q  = 1-Resonance+(cvRes?cvRes[n]:0.0f);
				f = 2.0f*sin(PI*fc/sr);
			}

			float x = in[n];
			if (x == 0)
				Clear();
			else
			{
				m_l = m_l + f*m_b;
				m_h = 0.5f*x - m_l - q*m_b;
				m_b = m_b + f*m_h;
			}

			out[0][n] = m_l;
			out[1][n] = m_b;
			out[2][n] = m_h;
			out[3][n] = m_l + m_h;
			out[4][n] = m_l - m_h;
		}
	}
};

class Biquad
{
public:
	enum Type { BAND, LOW, HIGH };

	Biquad(Type type, double frequency, double q, double rate):
	    x1(0), x2(0), y1(0), y2(0)
	{
		const double w = 2 * M_PI * frequency / rate;
		const double c = cos(w);
		const double alpha = sin(w) / (2 * q);
		const double a0 = 1 + alpha;

		if (type == BAND)
		{
			b0 = alpha; b1 = 0; b2 = -alpha;
		}
		else if (type == LOW)
		{
			b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2;
		}
		else
		{
			b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2;
		}

		b0 /= a0; b1 /= a0; b2 /= a0;
		a1 = -2 * c / a0;
		a2 = (1 - alpha) / a0;
	}

	double Sample(double x)
	{
		const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
		x2 = x1; x1 = x; y2 = y1; y1 = y;
		return y;
	}

private:
	double b0, b1, b2, a1, a2;
	double x1, x2, y1, y2;
};

static int g_fails = 0;

static void Fail(const char *msg)
{
	std::fprintf(stderr, "FAIL: %s\n", msg);
	g_fails++;
}

static void ControlFloat(SVFilterPlugin &p, const char *id, float v)
{
	p.GetChannelHandler()->Set(id, v);
	p.UpdateChannelHandler();
}

static void ControlMode(SVFilterPlugin &p, unsigned mode)
{
	int m = (int)mode;
	p.GetChannelHandler()->Set("Mode", m);
	p.UpdateChannelHandler();
}

static void FillSine(Sample &s, int n, float sr, float hz, float amp, int start=0)
{
	for (int i=0; i<n; i++)
		s.Set(i, amp * sinf(2.0f * 3.141592654f * hz * (float)(start+i) / sr));
}

static int CountNonFinite(SVFilterPlugin &p, int n)
{
	int c=0;
	for (int port=0; port<5; port++)
	{
		Sample *s=NULL;
		assert(p.GetOutput(port, &s));
		for (int i=0; i<n; i++)
			if (!std::isfinite((*s)[i])) c++;
	}
	return c;
}

static float MaxAbs(Sample *s, int n)
{
	float m=0;
	for (int i=0; i<n; i++)
	{
		float a=fabsf((*s)[i]);
		if (a>m) m=a;
	}
	return m;
}

static void TestMode0BitExact()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;

	SVFilterPlugin plugin;
	plugin.Initialise(&host);
	if (plugin.GetMode() != 0) Fail("new instance default Mode is not 0");

	Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));

	struct Case { float cut, res; int useCV; const char *name; } cases[] = {
		{0.0f, 0.0f, 0, "defaults"},
		{0.3f, 0.8f, 0, "mid/high-res"},
		{1.0f, 0.3f, 0, "cut1"},
		{0.2f, 0.5f, 1, "with-cv"},
	};

	double maxErr = 0.0;
	int compared = 0;
	for (unsigned c=0; c<sizeof(cases)/sizeof(cases[0]); c++)
	{
		plugin.Reset();
		ControlFloat(plugin, "Cutoff", cases[c].cut);
		ControlFloat(plugin, "Resonance", cases[c].res);
		ControlMode(plugin, 0);
		if (plugin.GetMode() != 0) Fail("Mode 0 did not stick");

		LegacyRef ref;
		ref.Cutoff = cases[c].cut;
		ref.Resonance = cases[c].res;
		ref.Clear();

		for (int block=0; block<32; block++)
		{
			if (block < 16)
				FillSine(in, BLOCK, (float)RATE, 220.0f + 40.0f*block, 0.7f, block*BLOCK);
			else
				for (int i=0; i<BLOCK; i++) in.Set(i, 0.0f);
			if (cases[c].useCV)
			{
				for (int i=0; i<BLOCK; i++)
				{
					cvC.Set(i, 0.05f * sinf(0.01f * (block*BLOCK+i)));
					cvR.Set(i, 0.02f);
				}
			}
			else
			{
				for (int i=0; i<BLOCK; i++) { cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }
			}

			if (block == 8)
				in.Set(BLOCK / 2, -0.0f);

			plugin.Execute();
			std::vector<float> inv(BLOCK), ic(BLOCK), ir(BLOCK);
			std::vector<float> e0(BLOCK), e1(BLOCK), e2(BLOCK), e3(BLOCK), e4(BLOCK);
			float *expected[5] = {&e0[0], &e1[0], &e2[0], &e3[0], &e4[0]};
			for (int i=0; i<BLOCK; i++)
			{
				inv[i]=in[i]; ic[i]=cvC[i]; ir[i]=cvR[i];
			}
			ref.Process(BLOCK, (float)RATE, &inv[0], &ic[0], &ir[0], expected);

			for (int p=0; p<5; p++)
			{
				Sample *o=NULL;
				assert(plugin.GetOutput(p, &o));
				for (int i=0; i<BLOCK; i++)
				{
					float err=fabsf((*o)[i]-expected[p][i]);
					if (err>maxErr) maxErr=err;
					compared++;
					if (err!=0.0f)
					{
						if (g_fails < 8)
							std::fprintf(stderr, "FAIL: Mode 0 mismatch case %s block %d n %d port %d %g vs %g\n",
								cases[c].name, block, i, p, (*o)[i], expected[p][i]);
						g_fails++;
					}
				}
			}
		}
	}
	std::printf("Mode 0 null test: %d samples compared, max abs error = %.10g (%s)\n",
		compared, maxErr, maxErr==0.0 ? "BIT-EXACT" : "NOT exact");
}

static void TestProperties()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = 8;
	host.SAMPLERATE = 44100;

	SVFilterPlugin fresh;
	fresh.Initialise(&host);
	if (fresh.GetMode()!=0 || fresh.GetCutoff()!=0.0f || fresh.GetResonance()!=0.0f)
		Fail("default property values");

	ControlFloat(fresh, "Cutoff", 0.25f);
	ControlFloat(fresh, "Resonance", 0.75f);
	std::map<std::string, Property *> oldMap;
	fresh.DuplicateProperties(oldMap);
	oldMap.erase("MODE");

	SVFilterPlugin fromOld;
	fromOld.Initialise(&host);
	assert(fromOld.LoadProperties(oldMap));
	if (fromOld.GetCutoff()!=0.25f || fromOld.GetResonance()!=0.75f)
		Fail("pre-Mode property map did not restore cutoff/resonance");
	if (fromOld.GetMode()!=0)
		Fail("new instance loaded from a map without MODE must stay Mode 0");

	SVFilterPlugin src;
	src.Initialise(&host);
	ControlFloat(src, "Cutoff", 0.4f);
	ControlFloat(src, "Resonance", 0.6f);
	ControlMode(src, 1);
	SVFilterPlugin dst;
	dst.Initialise(&host);
	assert(dst.CopyDevice(&src));
	if (dst.GetMode()!=1 || dst.GetCutoff()!=0.4f || dst.GetResonance()!=0.6f)
		Fail("CopyDevice did not round-trip Mode 1");

	for (std::map<std::string, Property *>::iterator it=oldMap.begin(); it!=oldMap.end(); ++it)
		delete it->second;

	std::printf("Property test: v1 load Mode=%u (expect 0), CopyDevice Mode=%u\n",
		fromOld.GetMode(), dst.GetMode());
}

static void TestRejectedInput(unsigned mode, int inputPort, float invalid)
{
	const int frames = 32;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = frames;
	Sample audio(frames), cutoffCV(frames), emphasisCV(frames);
	Sample *inputs[] = {&audio, &cutoffCV, &emphasisCV};
	SVFilterPlugin filter, reference;
	SVFilterPlugin *filters[] = {&filter, &reference};
	for (int i = 0; i < 2; ++i)
	{
		filters[i]->Initialise(&host);
		ControlMode(*filters[i], mode);
		ControlFloat(*filters[i], "Cutoff", 0.375f);
		ControlFloat(*filters[i], "Resonance", 0.7f);
		for (int port = 0; port < 3; ++port)
			assert(filters[i]->SetInput(port, inputs[port]));
	}

	int nonfinite = 0;
	int mismatches = 0;
	for (int block = 0; block < 4; ++block)
	{
		// Keep Classic driven so an unintended wipe is audible. Let TPT ring during the fault.
		const float faultBlockDrive = mode == 0 ? -0.2f : 0.0f;
		audio.Set(block == 1 || block == 2 ? faultBlockDrive : 0.4f);
		cutoffCV.Set(0.1f);
		emphasisCV.Set(-0.05f);
		if (block == 1)
			inputs[inputPort]->Set(GRANULARITY, 0.0f);

		reference.Execute();
		if (block == 1)
			inputs[inputPort]->Set(GRANULARITY, invalid);

		feclearexcept(FE_INVALID | FE_OVERFLOW);
		filter.Execute();
		const int exceptions = fetestexcept(FE_INVALID | FE_OVERFLOW);
		if (exceptions)
		{
			std::fprintf(stderr, "Mode %u, port %d, sample %.9g, block %d, FP flags %d\n",
			             mode, inputPort, invalid, block, exceptions);
			Fail("cable input raised an invalid or overflow exception");
		}

		for (int port = 0; port < 5; ++port)
		{
			Sample *actual = NULL, *expected = NULL;
			assert(filter.GetOutput(port, &actual));
			assert(reference.GetOutput(port, &expected));
			if (block == 1 && port == 0 && mode == 1 && (*expected)[GRANULARITY] == 0.0f)
				Fail("expected a ringing TPT reference");

			if (block == 1 && mode == 0 && inputPort == 0 && (*actual)[GRANULARITY] != 0.0f)
				Fail("Classic must wipe every output on rejected audio");

			for (int n = 0; n < frames; ++n)
			{
				nonfinite += !std::isfinite((*actual)[n]);
				mismatches += std::memcmp(&(*actual)[n], &(*expected)[n], sizeof(float)) != 0;
			}
		}
	}

	if (nonfinite || mismatches)
	{
		std::fprintf(stderr, "Mode %u input %d = %.9g: %d nonfinite outputs, %d differ from zero-input reference\n",
		             mode, inputPort, invalid, nonfinite, mismatches);
		Fail("a rejected input must behave like zero on the affected port");
	}
}

static void TestClassicRunaway()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;
	Sample audio(BLOCK), resCV(BLOCK);
	SVFilterPlugin filter, reference;
	SVFilterPlugin *filters[] = {&filter, &reference};
	for (unsigned i = 0; i < 2; ++i)
	{
		filters[i]->Initialise(&host);
		ControlFloat(*filters[i], "Cutoff", 1.0f);
		ControlFloat(*filters[i], "Resonance", 1.0f);
		assert(filters[i]->SetInput(0, &audio) && filters[i]->SetInput(2, &resCV));
	}

	// Full-scale negative damping can grow the original recurrence past the output type.
	// Then insert one exact zero before checking the first samples of a new note.
	for (unsigned block = 0; block < 18; ++block)
	{
		const bool recovery = block == 17;
		audio.Set(0.25f);
		resCV.Set(recovery ? 0.0f : -1.0f);
		if (recovery)
			audio.Set(0, 0.0f);

		feclearexcept(FE_INVALID | FE_OVERFLOW);
		filter.Execute();
		if (fetestexcept(FE_INVALID | FE_OVERFLOW) || CountNonFinite(filter, BLOCK))
			Fail("Classic recurrence overflow reached an output");

		if (recovery)
		{
			reference.Execute();
			for (unsigned port = 0; port < 5; ++port)
			{
				Sample *actual, *expected;
				assert(filter.GetOutput(port, &actual) && reference.GetOutput(port, &expected));
				for (int n = 0; n < BLOCK; ++n)
					if (std::memcmp(&(*actual)[n], &(*expected)[n], sizeof(float)))
						Fail("Classic retained history after the silence wipe");
			}
		}
	}
}

static void TestCableInputs()
{
	const float magnitudes[] = {
		std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::signaling_NaN(),
		std::numeric_limits<float>::infinity(), 4096.0f, 1e6f, 9999999.0f, 1e7f,
		1e20f, std::numeric_limits<float>::max()
	};
	for (unsigned mode = 0; mode < 2; ++mode)
	{
		for (unsigned port = 0; port < 3; ++port)
		{
			for (unsigned i = 0; i < sizeof(magnitudes) / sizeof(magnitudes[0]); ++i)
			{
				TestRejectedInput(mode, port, magnitudes[i]);
				TestRejectedInput(mode, port, -magnitudes[i]);
			}
		}
	}

	// Probe an unstable cutoff below Nyquist, aliasing cutoffs, and unstable damping.
	TestRejectedInput(0, 1, 5.0f);
	TestRejectedInput(0, 1, 32.0f);
	TestRejectedInput(0, 1, -32.0f);
	TestRejectedInput(0, 2, 32.0f);
	TestRejectedInput(0, 2, -32.0f);
}

static void TestKnobWrites(unsigned mode, unsigned mask, float invalid, bool usePanel)
{
	using namespace Spiral::Data;
	const unsigned frames = 32;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = frames;
	SVFilterPlugin filter, reference;
	filter.Initialise(&host);
	reference.Initialise(&host);
	ControlMode(filter, mode);
	ControlMode(reference, mode);
	Sample audio(frames);
	assert(filter.SetInput(0, &audio) && reference.SetInput(0, &audio));

	PropertySource panel(&filter, filter.GetChannelHandler());
	panel.Collect();
	const char *knobs[] = {"Cutoff", "Resonance"};
	const int fields[] = {panel.FindField("CUTOFF"), panel.FindField("RESONANCE")};
	assert(fields[0] >= 0 && fields[1] >= 0);
	float accepted[] = {0.0f, 0.0f};
	unsigned badReadbacks = 0, mismatches = 0, fpErrors = 0;

	for (unsigned block = 0; block < 13; ++block)
	{
		const bool endpointEdit = block == 9 || block == 11;
		// At startup only the defaults are known. At block 3 a good edit and a bad
		// edit arrive before the next render. The other knob keeps moving.
		for (unsigned k = 0; k < 2; ++k)
		{
			const bool fault = (mask & (1u << k)) && (block == 0 || (block >= 3 && block <= 5));
			if (!fault || block == 3)
			{
				float value = k ? 0.94f - 0.03f * block : 0.25f + 0.04f * block;
				if (block == 9)
					value = k ? 1e-18f : 0.0f;
				if (block == 11)
					value = k ? -0.0f : std::numeric_limits<float>::denorm_min();
				accepted[k] = value;
				if (endpointEdit && !usePanel)
				{
					using namespace Spiral::Core;
					FloatProperty edit(DefaultLinearFlags, accepted[k], 0, 1, 0.001f, 0.01f);
					filter.SynchronizeProperty(k ? "RESONANCE" : "CUTOFF", &edit);
				}
				else if (usePanel)
					assert(panel.Set(fields[k], ControlValue(double(value))));
				else
					filter.GetChannelHandler()->Set(knobs[k], value);
			}

			// Reject double-precision panel edits before they can round to a valid float.
			if (usePanel && block == 1)
			{
				const double bad[] = {nextafter(1.0, 2.0), nextafter(0.0, -1.0),
				                      std::numeric_limits<double>::max(), std::numeric_limits<double>::signaling_NaN()};
				for (unsigned j = 0; j < sizeof(bad) / sizeof(bad[0]); ++j)
				{
					feclearexcept(FE_INVALID | FE_OVERFLOW);
					badReadbacks += panel.Set(fields[k], ControlValue(bad[j]));
					fpErrors += fetestexcept(FE_INVALID | FE_OVERFLOW) != 0;
				}
			}

			if (fault)
			{
				if (usePanel)
					panel.Set(fields[k], ControlValue(double(invalid)));
				else
					filter.GetChannelHandler()->Set(knobs[k], invalid);
			}

			reference.GetChannelHandler()->Set(knobs[k], accepted[k]);
		}

		audio.Set(mode && ((block >= 3 && block <= 6) || endpointEdit) ? 0.0f : 0.4f);
		// A patch flush can run between a panel edit and the audio callback.
		if (endpointEdit && usePanel)
			filter.GetChannelHandler()->FlushChannels();
		filter.UpdateChannelHandler();
		reference.UpdateChannelHandler();
		feclearexcept(FE_INVALID | FE_OVERFLOW);
		filter.Execute();
		fpErrors += fetestexcept(FE_INVALID | FE_OVERFLOW) != 0;
		reference.Execute();
		panel.Refresh();
		for (unsigned k = 0; k < 2; ++k)
		{
			ControlValue shown;
			assert(panel.Get(fields[k], shown));
			const float actual = k ? filter.GetResonance() : filter.GetCutoff();
			badReadbacks += actual != accepted[k] || shown.number != double(accepted[k]);
		}

		for (unsigned port = 0; port < 5; ++port)
		{
			Sample *actual, *expected;
			assert(filter.GetOutput(port, &actual) && reference.GetOutput(port, &expected));
			if (mode && (block == 3 || endpointEdit) && port == 0 && MaxAbs(expected, frames) == 0)
				Fail("TPT reference must ring during the rejected write");

			for (unsigned n = 0; n < frames; ++n)
				mismatches += !std::isfinite((*actual)[n]) || std::memcmp(&(*actual)[n], &(*expected)[n], sizeof(float));
		}
	}

	if (badReadbacks || mismatches || fpErrors)
	{
		std::fprintf(stderr, "Mode %u mask %u panel %d invalid %g: %u readback errors, %u sample mismatches, %u FP errors\n",
		             mode, mask, usePanel, invalid, badReadbacks, mismatches, fpErrors);
		Fail("invalid knob edit changed a setting or the filter response");
	}
}

static void TestSavedKnobs()
{
	using namespace Spiral::Core;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	SVFilterPlugin filter;
	filter.Initialise(&host);

	for (unsigned named = 0; named <= 1; ++named)
	{
		const char *tokens[][2] = {{"0.375", "0.875"}, {"1.0000000001", "-1e-100"},
		                           {"1e100", "nan"}, {"-1e-999", "inf"}};
		for (unsigned i = 0; i < sizeof(tokens) / sizeof(tokens[0]); ++i)
		{
			Description patch;
			patch.Value(2).Value(std::string(tokens[i][0]));
			if (named)
				patch.Key("CUTOFF", "FloatProperty");

			patch.Value(std::string(tokens[i][1]));
			if (named)
				patch.Key("RESONANCE", "FloatProperty");

			patch.Value(0);
			if (named)
				patch.Key("MODE", "UnsignedProperty");

			Description::Reader reader(patch);
			filter.Apply(reader);
			if (filter.GetCutoff() != 0.375f || filter.GetResonance() != 0.875f)
				Fail("saved knob edit replaced the last valid setting");
		}
	}
}

static void TestKnobFaults()
{
	const float invalid[] = {
		std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::signaling_NaN(),
		std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
		nextafterf(0.0f, -1.0f), nextafterf(1.0f, 2.0f), -32.0f, 32.0f, -1e6f, 1e6f,
		-1e7f, 1e7f, -1e20f, 1e20f, -std::numeric_limits<float>::max(), std::numeric_limits<float>::max()
	};
	for (unsigned mode = 0; mode < 2; ++mode)
		for (unsigned mask = 1; mask <= 3; ++mask)
			for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
			{
				TestKnobWrites(mode, mask, invalid[i], false);
				TestKnobWrites(mode, mask, invalid[i], true);
			}
}

static void TestModeControls()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = 32;
	SVFilterPlugin filter;
	filter.Initialise(&host);
	PropertySource panel(&filter, filter.GetChannelHandler());
	panel.Collect();
	const int field = panel.FindField("MODE");
	assert(field >= 0);
	const double bad[] = {-1.0, -0.25, 0.25, 0.5, 0.75, 1.25, 2.0, 1e100, -1e100,
	                      std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
	                      -std::numeric_limits<double>::infinity()};
	const char *badText[] = {"", "invalid", "1oops", "0oops", "1e-9999"};

	for (unsigned mode = 0; mode <= 1; ++mode)
	{
		assert(panel.Set(field, ControlValue(double(mode))));
		for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
			if (panel.Set(field, ControlValue(bad[i])))
				Fail("panel accepted an invalid mode number");

		for (unsigned i = 0; i < sizeof(badText) / sizeof(badText[0]); ++i)
			if (panel.Set(field, ControlValue(std::string(badText[i]))))
				Fail("panel accepted an invalid mode token");

		filter.UpdateChannelHandler();
		filter.Execute();
		if (filter.GetMode() != mode)
			Fail("panel changed the accepted mode");

		UnsignedProperty saved(DefaultLinearFlags, 1 - mode, 0, 1, 1, 1);
		std::map<std::string, Property *> props;
		props["MODE"] = &saved;
		assert(filter.LoadProperties(props));
		if (filter.GetMode() != 1 - mode)
			Fail("old unsigned mode property did not load");

		// Float zero and the least subnormal have the bit patterns of valid mode IDs.
		const float bits = mode ? std::numeric_limits<float>::denorm_min() : 0.0f;
		FloatProperty wrongType(DefaultLinearFlags, bits, 0, 1, 1, 1);
		props["MODE"] = &wrongType;
		assert(filter.LoadProperties(props));
		if (filter.GetMode() != 1 - mode)
			Fail("mistyped mode property changed the selection");

		for (unsigned named = 0; named <= 1; ++named)
		{
			const char *tokens[] = {"1.5", "0oops", "-4294967295", "4294967296", "nan", "inf", "1", "0"};
			unsigned expected = filter.GetMode();
			for (unsigned i = 0; i < sizeof(tokens) / sizeof(tokens[0]); ++i)
			{
				Description savedPatch;
				savedPatch.Value(2);
				if (!named)
					savedPatch.Value(0.5f).Value(0.0f);

				savedPatch.Value(std::string(tokens[i]));
				if (named)
					savedPatch.Key("MODE", "UnsignedProperty");

				Description::Reader reader(savedPatch);
				filter.Apply(reader);
				if (std::string(tokens[i]) == "1" || std::string(tokens[i]) == "0")
					expected = tokens[i][0] - '0';

				if (filter.GetMode() != expected)
					Fail("saved selector must contain a complete, valid mode number");
			}
		}
	}
}

static void TestModeHistory(unsigned mode, bool inject)
{
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	SVFilterPlugin filter, reference;
	filter.Initialise(&host);
	SelectorCommands commands(filter);
	commands.Register("Mode");
	reference.Initialise(&host);
	ControlFloat(filter, "Cutoff", 0.375f);
	ControlFloat(reference, "Cutoff", 0.375f);
	ControlFloat(filter, "Resonance", 0.95f);
	ControlFloat(reference, "Resonance", 0.95f);
	Sample input(BLOCK);
	assert(filter.SetInput(0, &input) && reference.SetInput(0, &input));

	const unsigned other = 1 - mode;
	const unsigned bad[] = {2u, 3u, 255u, 65536u, 0x7fffffffu, 0x80000000u, 0xffffffffu};
	const unsigned faults = sizeof(bad) / sizeof(bad[0]);
	unsigned held = 0;
	unsigned mismatches = 0;
	unsigned badReadbacks = 0;
	for (unsigned block = 0; block < faults + 6; ++block)
	{
		unsigned expected = mode;
		if (block == 0)
			expected = 0;
		else if (block == faults + 3)
			expected = other;

		unsigned request = expected;
		const bool tail = block >= 2 && block < 2 + faults;
		if (inject && block == 0)
			request = bad[0];
		else if (inject && tail)
			request = bad[block - 2];

		// The reference explicitly forgets the old note at every genuine transition.
		if (held != expected)
			reference.Reset();

		held = expected;
		float drive = 0.35f;
		if (tail || block >= faults + 4)
			drive = mode == 1 ? 0.0f : 0.0001f;

		if (inject && !tail && block > 0)
		{
			// A later rejected edit must leave this block's pending selection intact.
			commands.Select("Mode", expected ? "0x1p0" : "-0.0");
			request = 255;
		}

		if (inject)
		commands.Reject("Mode", "MODE");
		ControlMode(filter, request);
		ControlMode(reference, expected);
		input.Set(drive);
		filter.Execute();
		reference.Execute();

		int shown = -1;
		assert(filter.GetChannelHandler()->Peek("Mode", 0, &shown, sizeof(shown)));
		badReadbacks += shown != static_cast<int>(expected) || filter.GetMode() != expected;
		for (unsigned port = 0; port < 5; ++port)
		{
			Sample *actual, *wanted;
			assert(filter.GetOutput(port, &actual) && reference.GetOutput(port, &wanted));
			if (mode == 1 && port == 0 && block == 2 && MaxAbs(wanted, BLOCK) == 0.0f)
				Fail("TPT reference must be ringing before the bad write");

			for (int n = 0; n < BLOCK; ++n)
				mismatches += std::memcmp(&(*actual)[n], &(*wanted)[n], sizeof(float)) != 0;
		}
	}

	if (mismatches || badReadbacks)
	{
		std::fprintf(stderr, "SVFilter mode %u, inject %d: %u output mismatches, %u bad readbacks\n",
		             mode, inject, mismatches, badReadbacks);
		Fail("mode history or selector readback differed from reference");
	}
}

static void TestMode1Stability()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;

	SVFilterPlugin plugin;
	plugin.Initialise(&host);
	ControlFloat(plugin, "Cutoff", 1.0f);
	ControlFloat(plugin, "Resonance", 1.0f);
	ControlMode(plugin, 1);
	if (plugin.GetMode()!=1) Fail("Mode 1 did not stick");

	Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));
	for (int i=0; i<BLOCK; i++) { cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }

	double peak = 0;
	int nans = 0;
	for (int block=0; block<RATE/BLOCK; block++)
	{
		for (int i=0; i<BLOCK; i++)
			in.Set(i, ((block*BLOCK+i) & 1) ? 0.9f : -0.9f);
		plugin.Execute();
		nans += CountNonFinite(plugin, BLOCK);
		for (int p=0; p<5; p++)
		{
			Sample *o=NULL;
			assert(plugin.GetOutput(p, &o));
			const float m = MaxAbs(o, BLOCK);
			if (m>peak) peak=m;
		}
	}
	std::printf("Mode 1 max-res/high-cut driven: peak = %.6g, nonfinite = %d\n", peak, nans);
	if (nans) Fail("Mode 1 produced NaN/Inf at max resonance / high cutoff");
	if (peak > 1000) Fail("Mode 1 peak exploded at max resonance / high cutoff");

	plugin.Reset();
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Cutoff", 0.25f);
	ControlFloat(plugin, "Resonance", 0.95f);
	float drivenSame = 0;
	for (int block=0; block<8; block++)
	{
		FillSine(in, BLOCK, (float)RATE, 1000.0f, 0.8f, block*BLOCK);
		plugin.Execute();
		Sample *ol=NULL;
		assert(plugin.GetOutput(0, &ol));
		const float m = MaxAbs(ol, BLOCK);
		if (m>drivenSame) drivenSame=m;
	}
	float residual = 0;
	float residualLast = 0;
	int lateNans = 0;
	for (int block=0; block<16; block++)
	{
		for (int i=0; i<BLOCK; i++) in.Set(i, 0.0f);
		plugin.Execute();
		lateNans += CountNonFinite(plugin, BLOCK);
		Sample *ol=NULL;
		assert(plugin.GetOutput(0, &ol));
		const float m = MaxAbs(ol, BLOCK);
		if (m>residual) residual=m;
		if (block==15) residualLast=m;
	}
	// At res=0.95, k=0.05 so Q=20. TPT low-pass gain at cutoff is Q, times
	// the 0.5 input scale, so a 0.8 sine can already reach ~8 while driven.
	// The earlier 6.20 residual was that high-Q ring, not extra energy.
	std::printf("Mode 1 same-settings driven LP peak = %.6g, residual peak = %.6g, late tail = %.6g, nonfinite = %d\n",
		drivenSame, residual, residualLast, lateNans);
	if (lateNans) Fail("Mode 1 silence tail produced NaN/Inf");
	if (residual == 0.0f) Fail("Mode 1 appears to wipe state on silence");
	if (residual > drivenSame * 1.25f)
		Fail("Mode 1 silence tail grew past the driven high-Q peak");
	if (residualLast > residual)
		Fail("Mode 1 silence tail did not decay");

	plugin.Reset();
	ControlMode(plugin, 0);
	ControlFloat(plugin, "Cutoff", 0.25f);
	ControlFloat(plugin, "Resonance", 0.5f);
	for (int block=0; block<4; block++)
	{
		FillSine(in, BLOCK, (float)RATE, 400.0f, 0.7f, block*BLOCK);
		plugin.Execute();
	}
	for (int i=0; i<BLOCK; i++) in.Set(i, 0.0f);
	plugin.Execute();
	Sample *ol=NULL;
	assert(plugin.GetOutput(0, &ol));
	const float m0sil = MaxAbs(ol, BLOCK);
	std::printf("Mode 0 silence wipe peak after zero input = %.10g\n", m0sil);
	if (m0sil != 0.0f) Fail("Mode 0 silence wipe was removed");
}

static void TestFrequencyResponse()
{
	const float cutoffHz = 1000.0f;
	const float cut = cutoffHz / 4000.0f;
	const float dampCV = 1.41421356237f - 1.0f;
	const float freqs[] = {250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f};
	const unsigned nfreq = sizeof(freqs) / sizeof(freqs[0]);
	double lpDb[5], hpDb[5], bpRms[5];
	int nans = 0;

	for (unsigned f=0; f<nfreq; f++)
	{
		HostInfo host = HostInfo();
		host.BUFSIZE = BLOCK;
		host.SAMPLERATE = RATE;
		SVFilterPlugin plugin;
		plugin.Initialise(&host);
		ControlFloat(plugin, "Cutoff", cut);
		ControlFloat(plugin, "Resonance", 0.0f);
		ControlMode(plugin, 1);

		Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);
		assert(plugin.SetInput(0, &in));
		assert(plugin.SetInput(1, &cvC));
		assert(plugin.SetInput(2, &cvR));
		for (int i=0; i<BLOCK; i++) { cvC.Set(i, 0.0f); cvR.Set(i, dampCV); }

		double sumIn=0, sumLP=0, sumHP=0, sumBP=0;
		int counted=0;
		for (int off=0; off<RATE; off+=BLOCK)
		{
			FillSine(in, BLOCK, (float)RATE, freqs[f], 1.0f, off);
			plugin.Execute();
			nans += CountNonFinite(plugin, BLOCK);
			if (off < RATE/4) continue;
			Sample *lp=NULL, *bp=NULL, *hp=NULL;
			assert(plugin.GetOutput(0, &lp));
			assert(plugin.GetOutput(1, &bp));
			assert(plugin.GetOutput(2, &hp));
			for (int i=0; i<BLOCK; i++)
			{
				sumIn += in[i]*in[i];
				sumLP += (*lp)[i]*(*lp)[i];
				sumHP += (*hp)[i]*(*hp)[i];
				sumBP += (*bp)[i]*(*bp)[i];
				counted++;
			}
		}
		const double inRms = sqrt(sumIn / counted);
		const double pass = 0.5 * inRms;
		lpDb[f] = 20.0 * log10((sqrt(sumLP / counted) / pass) + 1e-20);
		hpDb[f] = 20.0 * log10((sqrt(sumHP / counted) / pass) + 1e-20);
		bpRms[f] = sqrt(sumBP / counted);
		std::printf("Mode 1 FR at %.0f Hz: LP %.2f dB, HP %.2f dB, BP rms %.6g\n",
			freqs[f], lpDb[f], hpDb[f], bpRms[f]);
	}

	if (nans) Fail("Mode 1 frequency-response sweep produced NaN/Inf");
	if (fabs(lpDb[2] + 3.0) > 1.5) Fail("Mode 1 LP is not near -3 dB at cutoff");
	if (fabs(hpDb[2] + 3.0) > 1.5) Fail("Mode 1 HP is not near -3 dB at cutoff");
	if (lpDb[0] < -1.5) Fail("Mode 1 LP does not pass well below cutoff");
	if (hpDb[4] < -1.5) Fail("Mode 1 HP does not pass well above cutoff");

	unsigned peakAt = 0;
	for (unsigned f=1; f<nfreq; f++)
		if (bpRms[f] > bpRms[peakAt]) peakAt = f;
	std::printf("Mode 1 BP peak among sweep at %.0f Hz\n", freqs[peakAt]);
	if (peakAt != 2) Fail("Mode 1 BP does not peak at cutoff");
}

static void MatchesBiquads(double frequency, double q)
{
	const float cut = 0;
	const float cv1 = float(frequency / 4000.0);
	const float res = q >= 1 ? float(1 - 1 / q) : 0;
	const float cv2 = q >= 1 ? 0 : float(1 / q - 1);
	const double damping = 1 - double(res) + double(cv2);
	const int BS = 128;

	HostInfo host = HostInfo();
	host.BUFSIZE = BS;
	host.SAMPLERATE = RATE;
	SVFilterPlugin plugin;
	plugin.Initialise(&host);
	ControlFloat(plugin, "Cutoff", cut);
	ControlFloat(plugin, "Resonance", res);
	ControlMode(plugin, 1);

	Sample in(BS), cvC(BS), cvR(BS);
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));
	for (int i=0; i<BS; i++) { cvC.Set(i, cv1); cvR.Set(i, cv2); }

	Biquad band(Biquad::BAND, frequency, 1 / damping, RATE);
	Biquad low(Biquad::LOW, frequency, 1 / damping, RATE);
	Biquad high(Biquad::HIGH, frequency, 1 / damping, RATE);
	double peak[3] = {0, 0, 0};
	double worst[3] = {0, 0, 0};
	unsigned seed = 99;

	for (int block=0; block<RATE/BS; ++block)
	{
		for (int n=0; n<BS; ++n)
		{
			seed = seed * 1664525u + 1013904223u;
			in.Set(n, float(seed >> 8) / float(1u << 23) - 1.0f);
		}
		plugin.Execute();
		Sample *lp=NULL, *bp=NULL, *hp=NULL;
		assert(plugin.GetOutput(0, &lp));
		assert(plugin.GetOutput(1, &bp));
		assert(plugin.GetOutput(2, &hp));
		Sample *outs[3] = {lp, bp, hp};
		for (int n=0; n<BS; ++n)
		{
			const double x = 0.5 * in[n];
			const double expected[3] = {low.Sample(x), band.Sample(x) / damping, high.Sample(x)};
			for (int i=0; i<3; ++i)
			{
				peak[i] = peak[i] > fabs(expected[i]) ? peak[i] : fabs(expected[i]);
				const double err = fabs((*outs[i])[n] - expected[i]);
				if (err > worst[i]) worst[i] = err;
			}
		}
	}

	std::printf("TPT at %.0f Hz, Q %.3g against RBJ: low %.2g, band %.2g, high %.2g of each peak\n",
		frequency, 1 / damping, worst[0] / peak[0], worst[1] / peak[1], worst[2] / peak[2]);
	for (int i=0; i<3; ++i)
	{
		if (peak[i] <= 1e-3) Fail("RBJ peak too small");
		if (worst[i] > 2e-4 * peak[i]) Fail("TPT drifted from the matching RBJ biquad");
	}
}


static void TestHighQRingingAndRates()
{
	const int rates[] = {22050, 44100, 48000, 96000};
	const float cutoffHz = 1000.0f;
	const float cut = cutoffHz / 4000.0f;
	const float res = 0.95f;
	const float q = 1.0f / (1.0f - res);
	const float amp = 0.8f;
	const float expected = amp * 0.5f * q;
	const int bs = 64;

	for (unsigned r = 0; r < sizeof(rates) / sizeof(rates[0]); ++r)
	{
		const int sr = rates[r];
		HostInfo host = HostInfo();
		host.BUFSIZE = bs;
		host.SAMPLERATE = sr;
		SVFilterPlugin plugin;
		plugin.Initialise(&host);
		ControlMode(plugin, 1);
		ControlFloat(plugin, "Cutoff", cut);
		ControlFloat(plugin, "Resonance", res);

		Sample in(bs), cvC(bs), cvR(bs);
		assert(plugin.SetInput(0, &in));
		assert(plugin.SetInput(1, &cvC));
		assert(plugin.SetInput(2, &cvR));
		for (int i=0; i<bs; i++) { cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }

		float driven = 0;
		int nans = 0;
		const int settle = sr / bs;
		for (int block=0; block<settle; ++block)
		{
			FillSine(in, bs, (float)sr, cutoffHz, amp, block*bs);
			plugin.Execute();
			nans += CountNonFinite(plugin, bs);
			if (block + 8 >= settle)
			{
				Sample *ol=NULL;
				assert(plugin.GetOutput(0, &ol));
				const float m = MaxAbs(ol, bs);
				if (m>driven) driven=m;
			}
		}

		float firstTail=0, lastTail=0;
		for (int block=0; block<16; ++block)
		{
			for (int i=0; i<bs; i++) in.Set(i, 0.0f);
			plugin.Execute();
			nans += CountNonFinite(plugin, bs);
			Sample *ol=NULL;
			assert(plugin.GetOutput(0, &ol));
			const float m = MaxAbs(ol, bs);
			if (block==0) firstTail=m;
			if (block==15) lastTail=m;
		}

		std::printf("Mode 1 high-Q at %d Hz: expected LP peak ~%.2f, driven = %.4g, first silent = %.4g, late silent = %.4g, nonfinite = %d\n",
			sr, expected, driven, firstTail, lastTail, nans);
		if (nans) Fail("Mode 1 high-Q ringing produced NaN/Inf");
		if (driven < expected * 0.25f || driven > expected * 1.5f)
			Fail("Mode 1 high-Q driven peak is far from Q-scaled gain");
		if (firstTail > driven * 1.25f)
			Fail("Mode 1 silence tail exceeded the driven peak at the same settings");
		if (lastTail >= firstTail)
			Fail("Mode 1 high-Q tail did not decay");

		ControlMode(plugin, 0);
		FillSine(in, bs, (float)sr, 400.0f, 0.7f, 0);
		plugin.Execute();
		nans = CountNonFinite(plugin, bs);
		for (int i=0; i<bs; i++) in.Set(i, 0.0f);
		plugin.Execute();
		nans += CountNonFinite(plugin, bs);
		Sample *ol=NULL;
		assert(plugin.GetOutput(0, &ol));
		if (nans) Fail("Mode switch mid-stream produced NaN/Inf");
		if (MaxAbs(ol, bs) != 0.0f)
			Fail("Classic silence wipe failed after a mid-stream mode switch");

		plugin.Reset();
		ControlMode(plugin, 1);
		ControlFloat(plugin, "Cutoff", 1.0f);
		ControlFloat(plugin, "Resonance", 1.0f);
		float cvPeak=0;
		int cvNans=0;
		const float cvCuts[] = {1.0e6f, -1.0e6f, 32.0f, -8.0f};
		const float cvRes[] = {8.0f, -8.0f, 1.0e6f, 0.0f};
		for (int i=0; i<4; ++i)
		{
			for (int n=0; n<bs; ++n)
			{
				in.Set(n, ((n+i)&1) ? 0.9f : -0.9f);
				cvC.Set(n, cvCuts[i]);
				cvR.Set(n, cvRes[i]);
			}
			plugin.Execute();
			cvNans += CountNonFinite(plugin, bs);
			for (int p=0; p<5; ++p)
			{
				Sample *o=NULL;
				assert(plugin.GetOutput(p, &o));
				const float m = MaxAbs(o, bs);
				if (m>cvPeak) cvPeak=m;
			}
		}
		std::printf("Mode 1 CV extremes at %d Hz: peak = %.6g, nonfinite = %d\n", sr, cvPeak, cvNans);
		if (cvNans) Fail("Mode 1 CV extremes produced NaN/Inf");
		if (cvPeak > 1000) Fail("Mode 1 exploded under extreme CV");
	}
}

int main()
{
	const char *const commandKnobs[] = {"Cutoff", "Resonance"};
	for (int mode = 0; mode < 2; ++mode)
		KnobCommandTest::Check<SVFilterPlugin>(commandKnobs, "Mode", mode, 5);

	TestMode0BitExact();
	TestKnobFaults();
	TestSavedKnobs();
	TestCableInputs();
	TestClassicRunaway();
	TestProperties();
	TestModeControls();
	for (unsigned mode = 0; mode <= 1; ++mode)
	{
		TestModeHistory(mode, false);
		TestModeHistory(mode, true);
	}

	TestMode1Stability();
	TestHighQRingingAndRates();
	TestFrequencyResponse();
	MatchesBiquads(110, 2);
	MatchesBiquads(440, 400);
	MatchesBiquads(3520, 50);
	MatchesBiquads(12000, 400);
	MatchesBiquads(1000, 0.7);
	if (g_fails)
	{
		std::fprintf(stderr, "%d check(s) failed\n", g_fails);
		return 1;
	}
	std::printf("All SVFilter TPT prototype checks passed.\n");
	return 0;
}
