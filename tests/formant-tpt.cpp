// SPDX-License-Identifier: GPL-2.0-or-later
#include "FormantFilterPlugin.h"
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

static const int RATE = 44100;
static const int BLOCK = 64;


const double coeff[5][11]= {
{ 8.11044e-06,
8.943665402, -36.83889529, 92.01697887, -154.337906, 181.6233289,
-151.8651235,   89.09614114, -35.10298511, 8.388101016, -0.923313471
},
{4.36215e-06,
8.90438318, -36.55179099, 91.05750846, -152.422234, 179.1170248,
-149.6496211,87.78352223, -34.60687431, 8.282228154, -0.914150747
},
{ 3.33819e-06,
8.893102966, -36.49532826, 90.96543286, -152.4545478, 179.4835618,
-150.315433, 88.43409371, -34.98612086, 8.407803364, -0.932568035
},
{1.13572e-06,
8.994734087, -37.2084849, 93.22900521, -156.6929844, 184.596544,
-154.3755513, 90.49663749, -35.58964535, 8.478996281, -0.929252233
},
{4.09431e-07,
8.997322763, -37.20218544, 93.11385476, -156.2530937, 183.7080141,
-153.2631681, 89.59539726, -35.12454591, 8.338655623, -0.910251753
}
};

static const float kTestFormantHz[5][3] = {
	{ 730.f, 1090.f, 2440.f },
	{ 530.f, 1840.f, 2480.f },
	{ 270.f, 2290.f, 3010.f },
	{ 570.f,  840.f, 2410.f },
	{ 300.f,  870.f, 2240.f }
};
static const char *kVowelName[5] = { "A", "E", "I", "O", "U" };

// Frozen copy of the Classic Execute() body on this branch, including the
// denormal nudge and the Vowel CV mapping that does not write the knob.
struct LegacyRef
{
	double memory[5][10];

	LegacyRef()
	{
		Clear();
	}

	void Clear()
	{
		for (int i = 0; i < 5; i++)
			for (int j = 0; j < 10; j++)
				memory[i][j] = 0;
	}

	void Process(int bufsize, const float *in, int hasIn,
	             const float *cv, int hasCV, float knob, float *out)
	{
		float vowel = knob;
		float res, o[5], y = 0;

		for (int n = 0; n < bufsize; n++)
		{
			if (!hasIn)
			{
				Clear();
				y = 0;
			}
			else
			{
				float x = in[n];
				if ((x >= 0) && (x < 0.000000001))
					x += 0.000000001;
				else if ((x <= 0) && (x > -0.000000001))
					x -= 0.000000001;

				for (int v = 0; v < 5; v++)
				{
					res = (float)(coeff[v][0] * (x * 0.1f) +
						coeff[v][1] * memory[v][0] +
						coeff[v][2] * memory[v][1] +
						coeff[v][3] * memory[v][2] +
						coeff[v][4] * memory[v][3] +
						coeff[v][5] * memory[v][4] +
						coeff[v][6] * memory[v][5] +
						coeff[v][7] * memory[v][6] +
						coeff[v][8] * memory[v][7] +
						coeff[v][9] * memory[v][8] +
						coeff[v][10] * memory[v][9]);

					memory[v][9] = memory[v][8];
					memory[v][8] = memory[v][7];
					memory[v][7] = memory[v][6];
					memory[v][6] = memory[v][5];
					memory[v][5] = memory[v][4];
					memory[v][4] = memory[v][3];
					memory[v][3] = memory[v][2];
					memory[v][2] = memory[v][1];
					memory[v][1] = memory[v][0];
					memory[v][0] = (double)res;
					o[v] = res;
				}

				if (hasCV)
					vowel = fabs(cv[n]) * 4.0f;

				if (vowel < 1)
					y = Linear(0, 1, vowel, o[1], o[0]);
				else if (vowel > 1 && vowel < 2)
					y = Linear(0, 1, vowel - 1.0f, o[2], o[1]);
				else if (vowel > 2 && vowel < 3)
					y = Linear(0, 1, vowel - 2.0f, o[3], o[2]);
				else if (vowel > 3 && vowel < 4)
					y = Linear(0, 1, vowel - 3.0f, o[4], o[3]);
				else if (vowel == 4)
					y = o[4];
			}
			out[n] = y;
		}
	}
};

static int g_fails = 0;

static void Fail(const char *msg)
{
	std::fprintf(stderr, "FAIL: %s\n", msg);
	g_fails++;
}

static void ControlFloat(FormantFilterPlugin &p, const char *id, float v)
{
	p.GetChannelHandler()->Set(id, v);
	p.UpdateChannelHandler();
}

static void ControlMode(FormantFilterPlugin &p, unsigned mode)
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

static int CountNonFinite(FormantFilterPlugin &p, int n)
{
	int c=0;
	Sample *s=NULL;
	assert(p.GetOutput(0, &s));
	for (int i=0; i<n; i++)
		if (!std::isfinite((*s)[i])) c++;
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

	FormantFilterPlugin plugin;
	plugin.Initialise(&host);
	if (plugin.GetMode() != 0)
		Fail("new instance default Mode is not 0");

	Sample in(BLOCK), cv(BLOCK);
	assert(plugin.SetInput(0, &in));

	struct Case { float vowel; int useCV; const char *name; } cases[] = {
		{ 0.0f, 0, "A" },
		{ 1.0f, 0, "E" },
		{ 2.5f, 0, "I-O mid" },
		{ 4.0f, 0, "U" },
		{ 0.5f, 1, "with-cv" },
	};

	double maxErr = 0.0;
	int compared = 0;
	for (unsigned c=0; c<sizeof(cases)/sizeof(cases[0]); c++)
	{
		plugin.Reset();
		assert(plugin.SetInput(0, &in));
		if (cases[c].useCV)
			assert(plugin.SetInput(1, &cv));
		ControlFloat(plugin, "Vowel", cases[c].vowel);
		ControlMode(plugin, 0);
		if (plugin.GetMode() != 0)
			Fail("Mode 0 did not stick");

		LegacyRef ref;
		for (int block=0; block<40; block++)
		{
			if (block < 24)
				FillSine(in, BLOCK, (float)RATE, 220.0f + 15.0f*block, 0.8f, block*BLOCK);
			else
				for (int i=0; i<BLOCK; i++) in.Set(i, 0.0f);

			if (cases[c].useCV)
			{
				for (int i=0; i<BLOCK; i++)
					cv.Set(i, 0.2f * sinf(0.01f * (block*BLOCK+i)));
			}

			float xin[64], xcv[64], expected[64];
			for (int i=0; i<BLOCK; i++)
			{
				xin[i] = in[i];
				xcv[i] = cv[i];
			}

			plugin.Execute();
			ref.Process(BLOCK, xin, 1, xcv, cases[c].useCV, cases[c].vowel, expected);

			Sample *out=NULL;
			assert(plugin.GetOutput(0, &out));
			for (int i=0; i<BLOCK; i++)
			{
				const double err = fabs((double)(*out)[i] - (double)expected[i]);
				if (err > maxErr)
					maxErr = err;
				compared++;
			}
		}
	}

	std::printf("Mode 0 null test: %d samples compared, max abs error = %.10g%s\n",
		compared, maxErr, maxErr == 0.0 ? " (BIT-EXACT)" : "");
	if (maxErr != 0.0)
		Fail("Mode 0 is not bit-exact with the frozen Classic FormantFilter");
}

static void TestProperties()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = 8;
	host.SAMPLERATE = 44100;

	FormantFilterPlugin fresh;
	fresh.Initialise(&host);
	if (fresh.GetMode()!=0 || fresh.GetVowel()!=0.0f)
		Fail("default property values");

	ControlFloat(fresh, "Vowel", 2.5f);
	std::map<std::string, Property *> oldMap;
	fresh.DuplicateProperties(oldMap);
	oldMap.erase("MODE");

	FormantFilterPlugin fromOld;
	fromOld.Initialise(&host);
	assert(fromOld.LoadProperties(oldMap));
	if (fromOld.GetVowel()!=2.5f)
		Fail("pre-Mode property map did not restore Vowel");
	if (fromOld.GetMode()!=0)
		Fail("new instance loaded from a map without MODE must stay Mode 0");

	FormantFilterPlugin src;
	src.Initialise(&host);
	ControlFloat(src, "Vowel", 1.5f);
	ControlMode(src, 1);
	FormantFilterPlugin dst;
	dst.Initialise(&host);
	assert(dst.CopyDevice(&src));
	if (dst.GetMode()!=1 || dst.GetVowel()!=1.5f)
		Fail("CopyDevice did not round-trip Mode 1");

	for (std::map<std::string, Property *>::iterator it=oldMap.begin(); it!=oldMap.end(); ++it)
		delete it->second;

	std::printf("Property test: v1 load Mode=%u (expect 0), CopyDevice Mode=%u\n",
		fromOld.GetMode(), dst.GetMode());
}

static void TestModeControls()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = 32;
	FormantFilterPlugin filter;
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
		ChannelHandler *channel = filter.GetChannelHandler();
		const unsigned invalid = 0xffffffffu;
		if (channel->SetDataAt("Mode", 0, &invalid, 1))
			Fail("channel accepted a partial invalid selector");
		channel->Set("Mode", std::numeric_limits<float>::denorm_min());
		for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		{
			channel->Set("Mode", bad[i]);
			if (panel.Set(field, ControlValue(bad[i])))
					Fail("panel accepted an invalid mode number");
		}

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
				savedPatch.Value(1);
				if (!named)
					savedPatch.Value(0.5f);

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

static bool FaultAt(unsigned block, unsigned sample, unsigned frames)
{
	// An isolated spike followed by a burst that straddles the block boundary.
	return (block == 1 && (sample == 7 || sample >= frames - 2)) || (block == 2 && sample < 3);
}

static float CableFault(unsigned bits)
{
	float value;
	std::memcpy(&value, &bits, sizeof(value));
	return value;
}

static void TestVowelHistory(unsigned mode, unsigned bits)
{
	using namespace Spiral::Core;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	FormantFilterPlugin filter, reference;
	filter.Initialise(&host);
	reference.Initialise(&host);
	ControlMode(filter, mode);
	ControlMode(reference, mode);
	Sample audio(BLOCK);
	assert(filter.SetInput(0, &audio) && reference.SetInput(0, &audio));
	Sample *actual, *wanted;
	assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));
	ChannelHandler *channel = filter.GetChannelHandler();

	for (unsigned block = 0; block < 5; ++block)
	{
		const float selected[] = {0.5f, 3.25f, 3.25f, 0.25f, 4.0f};
		const float expected = selected[block];
		audio.Set(0.0f);
		if (block == 0)
			audio.Set(BLOCK - 1, 0.75f);

		ControlFloat(reference, "Vowel", expected);
		reference.Execute();
		feclearexcept(FE_INVALID | FE_OVERFLOW);
		// Mix a pending channel edit, an invalid-only block and a legacy property copy.
		if (block == 3)
		{
			FloatProperty copy(DefaultLinearFlags, expected, 0, 4, 0.0001f, 0.001f);
			filter.SynchronizeProperty("VOWEL", &copy);
		}
		else if (block != 2)
			channel->Set("Vowel", expected);
		if (block != 0)
			channel->Set("Vowel", CableFault(bits));
		filter.UpdateChannelHandler();
		filter.Execute();
		float pending;
		assert(channel->Peek("Vowel", 0, &pending, sizeof(pending)));
		if (pending != expected)
			Fail("vowel channel readback lost an accepted edit");
		if (fetestexcept(FE_INVALID | FE_OVERFLOW))
			Fail("invalid vowel edit raised a floating-point exception");
		if (filter.GetVowel() != expected)
			Fail("invalid vowel edit displaced the last valid knob setting");
		if (block == 1 && fabsf((*wanted)[0u]) <= 1e-7f)
			Fail("expected a ringing reference after the impulse");
		for (unsigned i = 0; i < BLOCK; ++i)
			if (std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)) != 0)
			{
				Fail("invalid vowel edit changed the ringing output");
				break;
			}
	}
}

static void TestVowelFaults()
{
	const unsigned bad[] = {0x7fc00001u, 0xffc00001u, 0x7f800001u, 0xff800001u,
	                        0x7f800000u, 0xff800000u, 0x7f7fffffu, 0xff7fffffu,
	                        0x60ad78ecu, 0xe0ad78ecu, 0x40800001u, 0x80000001u};
	for (unsigned mode = 0; mode < 2; ++mode)
		for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
			TestVowelHistory(mode, bad[i]);
}

static void TestPendingVowelControl()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	FormantFilterPlugin filter;
	filter.Initialise(&host);
	ChannelHandler *channel = filter.GetChannelHandler();
	PropertySource panel(&filter, channel);
	panel.Collect();
	const int field = panel.FindField("VOWEL");
	assert(field >= 0 && panel.Set(field, ControlValue(2.75)));
	const double invalid[] = {std::numeric_limits<double>::quiet_NaN(),
	                          std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
	                          1e300, -1e300, nextafter(4.0, 5.0), -1e-300};
	for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
	{
		if (panel.Set(field, ControlValue(invalid[i])))
			Fail("panel accepted a vowel outside [0,4]");
		channel->Set("Vowel", invalid[i]);
	}
	channel->FlushChannels();
	filter.UpdateChannelHandler();
	if (filter.GetVowel() != 2.75f)
		Fail("a panel or double channel edit displaced a pending vowel");

	const char *tokens[] = {"1.75", "1oops", "nan", "inf", "1e300", "-1e-999"};
	for (unsigned i = 0; i < sizeof(tokens) / sizeof(tokens[0]); ++i)
	{
		Description patch;
		patch.Value(1).Value(std::string(tokens[i])).Key("VOWEL", "FloatProperty");
		Description::Reader reader(patch);
		filter.Apply(reader);
	}
	filter.UpdateChannelHandler();
	filter.Execute();
	if (filter.GetVowel() != 1.75f)
		Fail("malformed patch displaced the last restored vowel");
}

static void TestCableFault(unsigned mode, unsigned ports, unsigned bits)
{
	const unsigned frames = 32;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = frames;
	FormantFilterPlugin filter, reference;
	filter.Initialise(&host);
	reference.Initialise(&host);
	ControlMode(filter, mode);
	ControlMode(reference, mode);
	ControlFloat(filter, "Vowel", 2.5f);
	ControlFloat(reference, "Vowel", 2.5f);
	Sample audio(frames), cv(frames);
	assert(filter.SetInput(0, &audio) && reference.SetInput(0, &audio));
	assert(filter.SetInput(1, &cv) && reference.SetInput(1, &cv));
	Sample *actual, *wanted;
	assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));

	unsigned mismatches = 0;
	int exceptions = 0;
	for (unsigned block = 0; block < 7; ++block)
	{
		if (block == 4)
		{
			// Disconnect an excited filter. Reconnect against cleared histories below.
			assert(filter.SetInput(0, NULL));
			filter.Execute();
			for (unsigned i = 0; i < frames; ++i)
				if ((*actual)[i] != 0.0f)
					Fail("disconnected Formant input must produce silence");
			continue;
		}

		if (block == 5)
		{
			assert(filter.SetInput(0, &audio));
			reference.Reset();
		}

		for (unsigned i = 0; i < frames; ++i)
		{
			const bool fault = FaultAt(block, i, frames);
			float drive = 0.0f;
			if ((block == 0 || block == 3) && i == frames - 1)
				drive = 0.75f;
			if (block == 2 && i >= 3)
				drive = 0.1f;
			audio.Set(i, fault && (ports & 1) ? 0.0f : drive);
			cv.Set(i, fault && (ports & 2) ? 0.0f : -0.3125f);
		}
		reference.Execute();
		for (unsigned i = 0; i < frames; ++i)
		{
			const bool fault = FaultAt(block, i, frames);
			if (fault && (ports & 1))
				audio.Set(i, CableFault(bits));
			if (fault && (ports & 2))
				cv.Set(i, CableFault(bits));
		}

		feclearexcept(FE_INVALID | FE_OVERFLOW);
		filter.Execute();
		exceptions |= fetestexcept(FE_INVALID | FE_OVERFLOW);
		if (block == 1 && fabsf((*wanted)[7u]) <= 1e-7f)
			Fail("expected a ringing reference at the fault");
		for (unsigned i = 0; i < frames; ++i)
			if (!std::isfinite((*actual)[i]) || std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)))
				++mismatches;
	}

	if (exceptions || mismatches)
	{
		std::fprintf(stderr, "Formant mode %u, port mask %u, bits %08x: %u differences, FP flags %d\n",
		             mode, ports, bits, mismatches, exceptions);
		Fail("bad cable input changed the output or filter history");
	}
}

static void TestCableInputs()
{
	// Binary32 magnitudes for quiet/signaling NaN, infinity, 4096, 1e6, 1e7, 1e20 and FLT_MAX.
	const unsigned faults[] = {0x7fc00001u, 0x7f800001u, 0x7f800000u, 0x45800000u,
	                           0x49742400u, 0x4b189680u, 0x60ad78ecu, 0x7f7fffffu};
	for (unsigned mode = 0; mode < 2; ++mode)
		for (unsigned ports = 1; ports <= 3; ++ports)
			for (unsigned i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i)
			{
				TestCableFault(mode, ports, faults[i]);
				TestCableFault(mode, ports, faults[i] | 0x80000000u);
			}
}

static void TestSelectorHistory(unsigned mode)
{
	using namespace Spiral::Core;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	FormantFilterPlugin filter, reference;
	filter.Initialise(&host);
	SelectorCommands commands(filter);
	commands.Register("Mode");
	reference.Initialise(&host);
	Sample input(BLOCK);
	assert(filter.SetInput(0, &input) && reference.SetInput(0, &input));

	ChannelHandler *channel = filter.GetChannelHandler();
	for (unsigned block = 0; block < 6; ++block)
	{
		const unsigned selected = block == 3 ? 1 - mode : mode;
		if (block == 3 || block == 4)
			reference.Clear();

		ControlMode(reference, selected);
		if (block == 2)
			channel->Set("Mode", static_cast<int>(1 - mode)); // Reverted before rendering.
		if (block != 1)
			commands.Select("Mode", selected ? "1000000000000000000e-18" : "-0.0");

		commands.Reject("Mode", "MODE");
		channel->Set("Mode", -1);
		filter.UpdateChannelHandler();
		input.Set(0.0f);
		if (block == 0 || block == 3)
			input.Set(BLOCK - 1, 0.5f);
		filter.Execute();
		reference.Execute();

		int shown = -1;
		assert(channel->Peek("Mode", 0, &shown, sizeof(shown)));
		if (filter.GetMode() != selected || shown != static_cast<int>(selected))
			Fail("invalid selector changed the pending mode");
		Sample *actual, *wanted;
		assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));
		if (block == 1 && MaxAbs(wanted, BLOCK) < 1e-7f)
			Fail("reference impulse must leave a ringing tail");
		for (int i = 0; i < BLOCK; ++i)
			if (std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)) != 0)
			{
				Fail("invalid edit or mode re-entry changed the audio history");
				break;
			}
	}
}

static double MeasureRms(FormantFilterPlugin &plugin, Sample &in, Sample &cv,
                         int sr, int bs, float hz, float vowel, int settle, int measure)
{
	plugin.Reset();
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Vowel", vowel);

	double sum = 0;
	int counted = 0;
	int nans = 0;
	const int total = settle + measure;
	for (int block=0; block<total; block++)
	{
		FillSine(in, bs, (float)sr, hz, 0.8f, block*bs);
		for (int i=0; i<bs; i++) cv.Set(i, 0.0f);
		plugin.Execute();
		nans += CountNonFinite(plugin, bs);
		if (block < settle)
			continue;
		Sample *out=NULL;
		assert(plugin.GetOutput(0, &out));
		for (int i=0; i<bs; i++)
		{
			const float y = (*out)[i];
			sum += (double)y * (double)y;
			counted++;
		}
	}
	if (nans)
		Fail("Mode 1 formant peak sweep produced NaN/Inf");
	return counted ? sqrt(sum / counted) : 0;
}

static void TestFormantPeaks()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;
	FormantFilterPlugin plugin;
	plugin.Initialise(&host);
	Sample in(BLOCK), cv(BLOCK);
	assert(plugin.SetInput(0, &in));
	// Leave Vowel CV disconnected so the knob selects the vowel.

	for (unsigned v=0; v<5; v++)
	{
		for (unsigned b=0; b<3; b++)
		{
			const float target = kTestFormantHz[v][b];
			if (target > RATE * 0.45f)
				continue;
			const float loHz = target * 0.85f;
			const float hiHz = target * 1.15f;
			const unsigned steps = 13;
			double bestRms = -1;
			float bestHz = 0;
			double at = 0;
			for (unsigned s = 0; s < steps; s++)
			{
				const float hz = loHz + (hiHz - loHz) * (float)s / (float)(steps - 1);
				const double rms = MeasureRms(plugin, in, cv, RATE, BLOCK, hz, (float)v, RATE/BLOCK/2, RATE/BLOCK/2);
				if (s == (steps - 1) / 2)
					at = rms;
				if (rms > bestRms)
				{
					bestRms = rms;
					bestHz = hz;
				}
			}
			const float tol = target * 0.08f;
			std::printf("Mode 1 %s F%u target %.0f Hz: rms %.4g, local peak %.0f Hz rms %.4g\n",
				kVowelName[v], b+1, target, at, bestHz, bestRms);
			if (fabsf(bestHz - target) > tol)
				Fail("Mode 1 formant peak is not near the target frequency");
		}
	}
}

static void TestMorphAndStability()
{
	const int rates[] = { 22050, 44100, 48000, 96000 };
	for (unsigned r=0; r<sizeof(rates)/sizeof(rates[0]); r++)
	{
		HostInfo host = HostInfo();
		host.BUFSIZE = BLOCK;
		host.SAMPLERATE = rates[r];
		FormantFilterPlugin plugin;
		plugin.Initialise(&host);
		Sample in(BLOCK), cv(BLOCK);
		assert(plugin.SetInput(0, &in));
		ControlMode(plugin, 1);
		ControlFloat(plugin, "Vowel", 0.0f);

		int nans = 0;
		float peak = 0;
		const int blocks = rates[r] / BLOCK;
		for (int block=0; block<blocks; block++)
		{
			const float pos = 4.0f * (float)block / (float)blocks;
			ControlFloat(plugin, "Vowel", pos);
			for (int i=0; i<BLOCK; i++)
			{
				const float phase = fmodf((float)(block * BLOCK + i) * 110.0f / (float)rates[r], 1.0f);
				in.Set(i, 2.0f * phase - 1.0f);
				cv.Set(i, 0.0f);
			}
			plugin.Execute();
			nans += CountNonFinite(plugin, BLOCK);
			Sample *out=NULL;
			assert(plugin.GetOutput(0, &out));
			const float m = MaxAbs(out, BLOCK);
			if (m > peak)
				peak = m;
		}

		assert(plugin.SetInput(1, &cv));
		ControlFloat(plugin, "Vowel", 0.0f);
		for (int block=0; block<blocks; block++)
		{
			const float pos = 4.0f * (float)block / (float)blocks;
			for (int i=0; i<BLOCK; i++)
			{
				const float phase = fmodf((float)(block * BLOCK + i) * 110.0f / (float)rates[r], 1.0f);
				in.Set(i, 2.0f * phase - 1.0f);
				cv.Set(i, pos / 4.0f);
			}
			plugin.Execute();
			nans += CountNonFinite(plugin, BLOCK);
			Sample *out=NULL;
			assert(plugin.GetOutput(0, &out));
			const float m = MaxAbs(out, BLOCK);
			if (m > peak)
				peak = m;
		}

		ControlMode(plugin, 0);
		FillSine(in, BLOCK, (float)rates[r], 400.0f, 0.7f, 0);
		plugin.Execute();
		nans += CountNonFinite(plugin, BLOCK);
		for (int i=0; i<BLOCK; i++) in.Set(i, 0.0f);
		plugin.Execute();
		nans += CountNonFinite(plugin, BLOCK);

		std::printf("Mode 1 morph at %d Hz: peak = %.6g, nonfinite = %d\n", rates[r], peak, nans);
		if (nans)
			Fail("Mode 1 morph / mode switch produced NaN/Inf");
		if (peak > 1000)
			Fail("Mode 1 morph exploded");
	}
}

int main()
{
	const char *const commandKnobs[] = {"Vowel"};
	for (int mode = 0; mode < 2; ++mode)
		KnobCommandTest::Check<FormantFilterPlugin>(commandKnobs, "Mode", mode, 1);

	TestMode0BitExact();
	TestProperties();
	TestVowelFaults();
	TestPendingVowelControl();
	TestCableInputs();
	TestModeControls();
	TestSelectorHistory(0);
	TestSelectorHistory(1);
	TestFormantPeaks();
	TestMorphAndStability();
	if (g_fails)
	{
		std::fprintf(stderr, "%d FormantFilter TPT checks failed.\n", g_fails);
		return 1;
	}
	std::printf("All FormantFilter TPT prototype checks passed.\n");
	return 0;
}
