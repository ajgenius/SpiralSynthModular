// SPDX-License-Identifier: GPL-2.0-or-later
#include "FilterPlugin.h"
#include "PropertySource.h"
#include "selector-commands.h"
#include "knob-commands.h"
using Spiral::Core::Property;
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fenv.h>
#include <stdint.h>
#include <limits>
#include <map>
#include <string>
#include <vector>

static const int FILTERGRAN = 50;
static const int RATE = 44100;
static const int BLOCK = 64;
static const float MAX_RES = 10;
static const float MIN_RES = 1;
static const float MAX_CUTOFF = 3000;
static const float MIN_CUTOFF = 500;

// Frozen copy of the Classic Execute() body on this branch, including the
// denormal nudge, 500-3000 clamp, quadratic cutoff, and 50-sample updates.
struct LegacyRef
{
	FILTER iir;
	float coefficients[4 * FILTER_SECTIONS + 1];
	float history[2 * FILTER_SECTIONS];
	float fs;

	LegacyRef(float sr):
	    fs(sr)
	{
		std::memset(coefficients, 0, sizeof(coefficients));
		std::memset(history, 0, sizeof(history));
		iir.length = FILTER_SECTIONS;
		iir.coef = coefficients;
		iir.history = history;
	}

	void Process(int bufsize, const float *in, int hasIn, const float *cvC, const float *cvR,
	             float fc, float q, bool revC, bool revR, float *out)
	{
		if (fc < 0)
			return;

		float y = 0;
		for (int n = 0; n < bufsize; n++)
		{
			if (!hasIn)
			{
				y = 0;
			}
			else
			{
				float x = in[n];
				if ((x >= 0) && (x < 0.000000001))
					x += 0.000000001;
				else if ((x <= 0) && (x > -0.000000001))
					x -= 0.000000001;

				float *coef = iir.coef + 1;
				double k = 0.25;
				float Cutoff = fc + (revC ? -(cvC ? cvC[n] : 0) : (cvC ? cvC[n] : 0)) * 1000;
				float Resonance = q + (revR ? -(cvR ? cvR[n] : 0) : (cvR ? cvR[n] : 0));
				Cutoff /= 2;
				if (Resonance > MAX_RES) Resonance = MAX_RES;
				if (Cutoff > MAX_CUTOFF) Cutoff = MAX_CUTOFF;
				if (Resonance < MIN_RES) Resonance = MIN_RES;
				if (Cutoff < MIN_CUTOFF) Cutoff = MIN_CUTOFF;

				if (n % FILTERGRAN == 0)
				{
					for (unsigned nInd = 0; nInd < iir.length; nInd++)
					{
						double a2 = ProtoCoef[nInd].a2;
						double a0 = ProtoCoef[nInd].a0;
						double a1 = ProtoCoef[nInd].a1;
						double b0 = ProtoCoef[nInd].b0;
						double b1 = ProtoCoef[nInd].b1 / Resonance;
						double b2 = ProtoCoef[nInd].b2;
						szxform(&a0, &a1, &a2, &b0, &b1, &b2, Cutoff * (Cutoff / 1000.0f), fs, &k, coef);
						coef += 4;
						iir.coef[0] = k;
					}
				}

				y = iir_filter(x / 0.5f, &iir);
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

static void ControlFloat(FilterPlugin &p, const char *id, float v)
{
	p.GetChannelHandler()->Set(id, v);
	p.UpdateChannelHandler();
}

static void ControlMode(FilterPlugin &p, unsigned mode)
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

static int CountNonFinite(FilterPlugin &p, int n)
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

static float KnobForHz(float hz, float sr)
{
	const float ny = sr * 0.49f;
	const float lo = 20.0f;
	const float t = (float)(log(hz / lo) / log(ny / lo));
	return 10.0f + t * (10010.0f - 10.0f);
}

static void TestMode0BitExact()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;

	{
		FilterPlugin fresh;
		fresh.Initialise(&host);
		if (fresh.GetMode() != 0)
			Fail("new instance default Mode is not 0");
	}

	Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);

	struct Case { float fc, q; int useCV; const char *name; } cases[] = {
		{ 100.0f, 1.0f, 0, "defaults" },
		{ 4000.0f, 2.0f, 0, "mid" },
		{ 10010.0f, 11.0f, 0, "max" },
		{ 2500.0f, 1.5f, 1, "with-cv" },
	};

	double maxErr = 0.0;
	int compared = 0;
	for (unsigned c=0; c<sizeof(cases)/sizeof(cases[0]); c++)
	{
		/* A fresh instance starts with zero history. Public Reset does not
		   clear Classic history, and a "silent" Classic block is nudged by
		   1e-9 (the denormal workaround), so reuse would leak a tail. */
		FilterPlugin plugin;
		plugin.Initialise(&host);
		assert(plugin.SetInput(0, &in));
		assert(plugin.SetInput(1, &cvC));
		assert(plugin.SetInput(2, &cvR));
		ControlFloat(plugin, "Cutoff", cases[c].fc);
		ControlFloat(plugin, "Resonance", cases[c].q);
		ControlMode(plugin, 0);
		LegacyRef ref((float)RATE);
		for (int block=0; block<40; block++)
		{
			if (block < 24)
				FillSine(in, BLOCK, (float)RATE, 220.0f + 15.0f*block, 0.8f, block*BLOCK);
			else
				for (int i=0; i<BLOCK; i++) in.Set(i, 0.0f);

			for (int i=0; i<BLOCK; i++)
			{
				if (cases[c].useCV)
				{
					cvC.Set(i, 0.2f * sinf(0.01f * (block*BLOCK+i)));
					cvR.Set(i, 0.05f);
				}
				else
				{
					cvC.Set(i, 0.0f);
					cvR.Set(i, 0.0f);
				}
			}

			float xin[64], xc[64], xr[64], expected[64];
			for (int i=0; i<BLOCK; i++)
			{
				xin[i] = in[i];
				xc[i] = cvC[i];
				xr[i] = cvR[i];
			}

			plugin.Execute();
			ref.Process(BLOCK, xin, 1, xc, xr, cases[c].fc, cases[c].q, false, false, expected);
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
		Fail("Mode 0 is not bit-exact with the frozen Classic Filter");
}

static void TestProperties()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = 8;
	host.SAMPLERATE = 44100;

	FilterPlugin fresh;
	fresh.Initialise(&host);
	if (fresh.GetMode()!=0)
		Fail("default Mode is not 0");

	ControlFloat(fresh, "Cutoff", 2500.0f);
	ControlFloat(fresh, "Resonance", 2.5f);
	std::map<std::string, Property *> oldMap;
	fresh.DuplicateProperties(oldMap);
	oldMap.erase("MODE");

	FilterPlugin fromOld;
	fromOld.Initialise(&host);
	assert(fromOld.LoadProperties(oldMap));
	if (fromOld.GetCutoff()!=2500.0f)
		Fail("pre-Mode property map did not restore Cutoff");
	if (fromOld.GetMode()!=0)
		Fail("new instance loaded from a map without MODE must stay Mode 0");

	FilterPlugin src;
	src.Initialise(&host);
	ControlFloat(src, "Cutoff", 4000.0f);
	ControlFloat(src, "Resonance", 3.0f);
	ControlMode(src, 1);
	FilterPlugin dst;
	dst.Initialise(&host);
	assert(dst.CopyDevice(&src));
	if (dst.GetMode()!=1 || dst.GetCutoff()!=4000.0f)
		Fail("CopyDevice did not round-trip Mode 1");

	for (std::map<std::string, Property *>::iterator it=oldMap.begin(); it!=oldMap.end(); ++it)
		delete it->second;

	std::printf("Property test: v2 load Mode=%u (expect 0), CopyDevice Mode=%u\n",
		fromOld.GetMode(), dst.GetMode());
}

static void TestModeControls()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = 32;
	FilterPlugin filter;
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
				savedPatch.Value(2);
				if (!named)
				{
					savedPatch.Value(4500.0f);
					savedPatch.Value(4.0f);
					savedPatch.Value(false);
					savedPatch.Value(false);
				}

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

static void TestSelectorHistory(unsigned startingMode)
{
	using namespace Spiral::Core;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	FilterPlugin filter;
	filter.Initialise(&host);
	SelectorCommands commands(filter);
	commands.Register("Mode");
	ControlFloat(filter, "Cutoff", 4500.0f);
	ControlFloat(filter, "Resonance", 4.0f);
	Sample audio(BLOCK);
	assert(filter.SetInput(0, &audio));
	ChannelHandler *channel = filter.GetChannelHandler();

	for (unsigned epoch = 0; epoch < 3; ++epoch)
	{
		const int selected = epoch == 1 ? 1 - startingMode : startingMode;
		// A fresh filter gives the expected silence floor even with Classic's denormal nudge.
		FilterPlugin reference;
		reference.Initialise(&host);
		ControlFloat(reference, "Cutoff", 4500.0f);
		ControlFloat(reference, "Resonance", 4.0f);
		ControlMode(reference, selected);
		assert(reference.SetInput(0, &audio));

		for (unsigned block = 0; block < 3; ++block)
		{
			if (block == 2)
				channel->Set("Mode", 1 - selected);
			if (block != 1)
				commands.Select("Mode", selected ? "1000000000000000000e-18" : "-0.0");

			commands.Reject("Mode", "MODE");
			channel->Set("Mode", -1);
			if (block == 0)
			{
				// Patch loading flushes the live properties back to the panel after Apply.
				Description patch;
				patch.Value(2);
				patch.Value(std::string("1oops"));
				patch.Key("MODE", "UnsignedProperty");
				Description::Reader reader(patch);
				filter.Apply(reader);
				channel->FlushChannels();
			}
			filter.UpdateChannelHandler();

			audio.Set(0.0f);
			if ((epoch < 2 && block == 0) || (epoch == 2 && block == 1))
				audio.Set(BLOCK - 1, 0.5f);
			filter.Execute();
			reference.Execute();

			int shown = -1;
			assert(channel->Peek("Mode", 0, &shown, sizeof(shown)));
			if (filter.GetMode() != static_cast<unsigned>(selected) || shown != selected)
				Fail("invalid selector displaced the accepted Filter mode");

			Sample *actual, *wanted;
			assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));
			if (epoch < 2 && block == 1 && MaxAbs(wanted, BLOCK) < 1e-6f)
				Fail("reference impulse must leave a ringing tail");
			for (int i = 0; i < BLOCK; ++i)
				if (std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)) != 0)
				{
					Fail("invalid selector or mode re-entry changed Filter history");
					break;
				}
		}
	}
}

static void TestKnobHistory(unsigned mode, bool cutoff, float bad)
{
	using namespace Spiral::Core;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	FilterPlugin filter, reference;
	filter.Initialise(&host);
	reference.Initialise(&host);
	Sample audio(BLOCK);
	assert(filter.SetInput(0, &audio) && reference.SetInput(0, &audio));
	Sample *actual, *wanted;
	assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));
	ChannelHandler *channel = filter.GetChannelHandler();
	const char *label = cutoff ? "Cutoff" : "Resonance";

	const char *key = cutoff ? "CUTOFF" : "RESONANCE";
	ControlMode(filter, mode);
	ControlMode(reference, mode);
	ControlFloat(filter, "Cutoff", 4500.0f);
	ControlFloat(reference, "Cutoff", 4500.0f);
	ControlFloat(filter, "Resonance", 4.0f);
	ControlFloat(reference, "Resonance", 4.0f);
	const float cutoffs[] = {4500, 3200, 3200, 6100, 4000};
	const float resonances[] = {4, 7, 7, 2, 5};

	for (unsigned block = 0; block < 5; ++block)
	{
		const float expected = cutoff ? cutoffs[block] : resonances[block];
		audio.Set(0.0f);
		if (block == 0)
			audio.Set(BLOCK - 1, 0.75f);
		ControlFloat(reference, label, expected);
		reference.Execute();

		feclearexcept(FE_INVALID | FE_OVERFLOW);
		FloatProperty edit(DefaultLinearFlags, expected, 0, 10010, 0.01f, 1.0f);
		if (block == 3)
			filter.SynchronizeProperty(key, &edit);
		else if (block != 2)
			channel->Set(label, expected);
		if (block == 1 || block == 2 || block == 3)
			channel->Set(label, bad);
		filter.UpdateChannelHandler();
		filter.Execute();
		float shown;
		assert(channel->Peek(label, 0, &shown, sizeof(shown)));
		if (fetestexcept(FE_INVALID | FE_OVERFLOW))
			Fail("invalid knob edit raised a floating-point exception");
		if (shown != expected || (cutoff ? filter.GetCutoff() : filter.GetResonance()) != expected)
			Fail("invalid knob edit displaced the last accepted setting");
		if (block == 1 && std::fabs((*wanted)[0u]) < 1e-7f)
			Fail("expected a ringing Filter reference");
		for (unsigned j = 0; j < BLOCK; ++j)
			if (std::memcmp(&(*actual)[j], &(*wanted)[j], sizeof(float)))
			{
				Fail("invalid knob edit changed Filter history");
				break;
			}
	}
}

static void TestKnobFaults()
{
	const uint32_t faults[] = {0x7fc00001u, 0x7f800001u, 0x7f800000u, 0x7f7fffffu, 0x60ad78ecu};
	for (unsigned mode = 0; mode < 2; ++mode)
		for (unsigned knob = 0; knob < 2; ++knob)
		{
			const bool cutoff = knob == 0;
			for (unsigned j = 0; j < sizeof(faults) / sizeof(faults[0]); ++j)
				for (unsigned sign = 0; sign < 2; ++sign)
				{
					const uint32_t bits = faults[j] | (sign << 31);
					float bad;
					std::memcpy(&bad, &bits, sizeof(bad));
					TestKnobHistory(mode, cutoff, bad);
				}
			TestKnobHistory(mode, cutoff, nextafterf(cutoff ? 10.0f : 1.0f, 0.0f));
			TestKnobHistory(mode, cutoff, nextafterf(cutoff ? 10010.0f : 11.0f, 20000.0f));
		}
}

static void TestPendingKnobControls()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	FilterPlugin filter;
	filter.Initialise(&host);
	ChannelHandler *channel = filter.GetChannelHandler();
	PropertySource panel(&filter, channel);
	panel.Collect();

	for (unsigned knob = 0; knob < 2; ++knob)
	{
		const char *key = knob == 0 ? "CUTOFF" : "RESONANCE";
		const double low = knob == 0 ? 10.0 : 1.0;
		const double high = knob == 0 ? 10010.0 : 11.0;
		const float selected = knob == 0 ? 4900.0f : 5.75f;
		const int field = panel.FindField(key);
		assert(field >= 0);
		const char *label = knob == 0 ? "Cutoff" : "Resonance";
		assert(panel.Set(field, ControlValue(double(selected))));
		const double bad[] = {std::numeric_limits<double>::quiet_NaN(),
		                      std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
		                      1e300, -1e300, nextafter(low, 0.0), nextafter(high, 20000.0)};
		for (unsigned j = 0; j < sizeof(bad) / sizeof(bad[0]); ++j)
		{
			channel->Set(label, bad[j]);
			if (panel.Set(field, ControlValue(bad[j])))
				Fail("panel accepted an out-of-range Filter knob edit");
		}
		Description badPatch;
		badPatch.Value(2).Value(std::string("1oops")).Key(key, "FloatProperty");
		Description::Reader invalid(badPatch);
		filter.Apply(invalid);
		channel->FlushChannels();
		filter.UpdateChannelHandler();
		if ((knob == 0 ? filter.GetCutoff() : filter.GetResonance()) != selected)
			Fail("an invalid patch restore displaced a pending knob edit");

		Description patch;
		patch.Value(2).Value(selected + 1.0f).Key(key, "FloatProperty");
		Description::Reader valid(patch);
		filter.Apply(valid);
		channel->Set(label, bad[0]);
		filter.UpdateChannelHandler();
		if ((knob == 0 ? filter.GetCutoff() : filter.GetResonance()) != selected + 1.0f)
			Fail("restored knob edit was lost on the next channel update");
	}
}

static bool CableFaultAt(unsigned block, unsigned sample)
{
	// Hit both Classic coefficient updates and cross the audio block boundary.
	return (block == 1 && (sample == 0 || sample == FILTERGRAN || sample >= BLOCK - 2))
	    || (block == 2 && sample < 3);
}

static void TestCableFault(unsigned mode, unsigned ports, uint32_t bits)
{
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	Sample audio(BLOCK), cutoffCV(BLOCK), resonanceCV(BLOCK);
	Sample *cables[] = {&audio, &cutoffCV, &resonanceCV};
	FilterPlugin filter, reference;
	FilterPlugin *devices[] = {&filter, &reference};
	for (unsigned d = 0; d < 2; ++d)
	{
		FilterPlugin &device = *devices[d];
		device.Initialise(&host);
		for (unsigned port = 0; port < 3; ++port)
			assert(device.SetInput(port, cables[port]));
		device.GetChannelHandler()->Set("RevC", (bits >> 31) != 0);
		device.GetChannelHandler()->Set("RevR", (bits >> 31) != 0);
		ControlMode(device, mode);
		ControlFloat(device, "Cutoff", 4500.0f);
		ControlFloat(device, "Resonance", 4.0f);
	}
	Sample *actual, *wanted;
	assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));

	float rejected;
	std::memcpy(&rejected, &bits, sizeof(rejected));
	unsigned differences = 0;
	int exceptions = 0;
	for (unsigned block = 0; block < 8; ++block)
	{
		if (block == 4)
		{
			// Filter outputs silence and pauses its history while audio is unplugged.
			assert(filter.SetInput(0, NULL));
			filter.Execute();
			for (unsigned j = 0; j < BLOCK; ++j)
				if ((*actual)[j] != 0.0f)
					Fail("disconnected Filter must output silence");

			assert(filter.SetInput(0, &audio));
			continue;
		}

		for (unsigned j = 0; j < BLOCK; ++j)
		{
			float drive = 0.0f;
			if ((block == 0 || block == 3) && j == BLOCK - 1)
				drive = 0.75f;
			if (block == 2 && j >= 3)
				drive = -0.125f;

			const bool fault = CableFaultAt(block, j);
			cables[0]->Set(j, fault && (ports & 1) ? 0.0f : drive);
			cables[1]->Set(j, fault && (ports & 2) ? 0.0f : 0.375f);
			cables[2]->Set(j, fault && (ports & 4) ? 0.0f : -0.75f);
		}
		reference.Execute();

		for (unsigned j = 0; j < BLOCK; ++j)
			if (CableFaultAt(block, j))
				for (unsigned port = 0; port < 3; ++port)
					if (ports & (1u << port))
						cables[port]->Set(j, rejected);

		feclearexcept(FE_INVALID | FE_OVERFLOW);
		filter.Execute();
		exceptions |= fetestexcept(FE_INVALID | FE_OVERFLOW);
		if ((block == 1 || block == 5) && std::fabs((*wanted)[0u]) < 1e-7f)
			Fail("expected a ringing Filter reference");
		for (unsigned j = 0; j < BLOCK; ++j)
			if (!std::isfinite((*actual)[j]) || std::memcmp(&(*actual)[j], &(*wanted)[j], sizeof(float)))
				++differences;
	}

	if (differences || exceptions)
	{
		std::fprintf(stderr, "Filter mode %u, port mask %u, bits %08x: %u differences, FP flags %d\n",
		             mode, ports, bits, differences, exceptions);
		Fail("bad cable sample changed Filter output or history");
	}
}

static void TestCableInputs()
{
	// Binary32 magnitudes for quiet/signaling NaN, infinity, 4096, 1e6, 1e7 and larger values.
	const uint32_t faults[] = {0x7fc00001u, 0x7f800001u, 0x7f800000u, 0x45800000u,
	                           0x49742400u, 0x4b189680u, 0x60ad78ecu, 0x7f7fffffu};
	for (unsigned mode = 0; mode < 2; ++mode)
		for (unsigned ports = 1; ports < 8; ++ports)
			for (unsigned i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i)
			{
				TestCableFault(mode, ports, faults[i]);
				TestCableFault(mode, ports, faults[i] | 0x80000000u);
			}
}

static double MeasureRms(FilterPlugin &plugin, Sample &in, Sample &cvC, Sample &cvR,
                         int sr, int bs, float hz, float knob, int settle, int measure)
{
	plugin.Reset();
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Cutoff", knob);
	ControlFloat(plugin, "Resonance", 1.0f);

	double sum = 0;
	int counted = 0;
	int nans = 0;
	const int total = settle + measure;
	for (int block=0; block<total; block++)
	{
		FillSine(in, bs, (float)sr, hz, 0.8f, block*bs);
		for (int i=0; i<bs; i++) { cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }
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
		Fail("Mode 1 frequency-response sweep produced NaN/Inf");
	return counted ? sqrt(sum / counted) : 0;
}

static void TestFrequencyResponse()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;
	FilterPlugin plugin;
	plugin.Initialise(&host);
	Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));

	const float cuts[] = { 250.0f, 1000.0f, 4000.0f };
	for (unsigned c=0; c<3; c++)
	{
		const float fc = cuts[c];
		const float knob = KnobForHz(fc, (float)RATE);
		const double lo = MeasureRms(plugin, in, cvC, cvR, RATE, BLOCK, fc / 8.0f, knob, RATE/BLOCK/2, RATE/BLOCK/2);
		const double at = MeasureRms(plugin, in, cvC, cvR, RATE, BLOCK, fc, knob, RATE/BLOCK/2, RATE/BLOCK/2);
		const double oct = MeasureRms(plugin, in, cvC, cvR, RATE, BLOCK, fc * 2.0f, knob, RATE/BLOCK/2, RATE/BLOCK/2);
		const double atDb = 20.0 * log10((at / (lo + 1e-20)) + 1e-20);
		const double octDb = 20.0 * log10((oct / (lo + 1e-20)) + 1e-20);
		const double g1 = tan(M_PI * (double)fc / (double)RATE);
		const double g2 = tan(M_PI * (2.0 * (double)fc) / (double)RATE);
		const double expectOct = -10.0 * log10(1.0 + pow(g2 / g1, 8.0));
		std::printf("Mode 1 FR at %.0f Hz: low rms %.4g, at cutoff %.2f dB, +1 oct %.2f dB (prewarped expect %.2f)\n",
			fc, lo, atDb, octDb, expectOct);
		if (fabs(atDb + 3.0) > 1.5)
			Fail("Mode 1 is not near -3 dB at the TPT cutoff");
		if (fabs(octDb - expectOct) > 1.5)
			Fail("Mode 1 is not near the prewarped -24 dB/oct response an octave above cutoff");
	}
}

static double DiffEnergy(FilterPlugin &plugin, Sample &in, Sample &cvC, Sample &cvR,
                         unsigned mode, int settle, int blocks)
{
	plugin.Reset();
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));
	ControlMode(plugin, mode);
	ControlFloat(plugin, "Resonance", 1.0f);
	ControlFloat(plugin, "Cutoff", 2000.0f);
	double sum = 0;
	int nans = 0;
	float prev = 0;
	bool have = false;
	int counted = 0;
	const int total = settle + blocks;
	for (int block=0; block<total; block++)
	{
		const float t = (block < settle) ? 0.0f : (float)(block - settle) / (float)(blocks - 1);
		ControlFloat(plugin, "Cutoff", 2000.0f + t * 7000.0f);
		for (int i=0; i<BLOCK; i++) { in.Set(i, 0.5f); cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }
		plugin.Execute();
		nans += CountNonFinite(plugin, BLOCK);
		if (block < settle)
			continue;
		Sample *out=NULL;
		assert(plugin.GetOutput(0, &out));
		for (int i=0; i<BLOCK; i++)
		{
			const float y = (*out)[i];
			if (have)
			{
				const double d = (double)y - (double)prev;
				sum += d * d;
				counted++;
			}
			prev = y;
			have = true;
		}
	}
	if (nans)
		Fail("cutoff sweep produced NaN/Inf");
	return counted ? sqrt(sum / counted) : 0;
}

static void TestZipper()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;
	FilterPlugin plugin;
	plugin.Initialise(&host);
	Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));

	const int settle = 8;
	const int blocks = 16;
	const double classic = DiffEnergy(plugin, in, cvC, cvR, 0, settle, blocks);
	const double tpt = DiffEnergy(plugin, in, cvC, cvR, 1, settle, blocks);
	std::printf("Zipper metric (RMS of first differences on a DC cutoff sweep): Classic %.6g, TPT %.6g\n",
		classic, tpt);
	if (tpt >= classic)
		Fail("Mode 1 zipper energy is not below Classic");
	if (tpt > classic * 0.6)
		Fail("Mode 1 did not reduce zipper energy enough versus Classic");
}

static void TestStabilityAndRates()
{
	const int rates[] = { 22050, 44100, 48000, 96000 };
	for (unsigned r=0; r<sizeof(rates)/sizeof(rates[0]); r++)
	{
		HostInfo host = HostInfo();
		host.BUFSIZE = BLOCK;
		host.SAMPLERATE = rates[r];
		FilterPlugin plugin;
		plugin.Initialise(&host);
		Sample in(BLOCK), cvC(BLOCK), cvR(BLOCK);
		assert(plugin.SetInput(0, &in));
		assert(plugin.SetInput(1, &cvC));
		assert(plugin.SetInput(2, &cvR));
		ControlMode(plugin, 1);
		ControlFloat(plugin, "Cutoff", 10010.0f);
		ControlFloat(plugin, "Resonance", 11.0f);

		int nans = 0;
		float peak = 0;
		const int blocks = rates[r] / BLOCK;
		for (int block=0; block<blocks; block++)
		{
			FillSine(in, BLOCK, (float)rates[r], 400.0f, 0.9f, block*BLOCK);
			for (int i=0; i<BLOCK; i++)
			{
				const float cv = ((block + i) & 1) ? 8.0f : -8.0f;
				cvC.Set(i, (block & 2) ? 1.0e6f : cv);
				cvR.Set(i, (block & 4) ? 1.0e6f : cv);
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
		for (int i=0; i<BLOCK; i++) { cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }
		plugin.Execute();
		nans += CountNonFinite(plugin, BLOCK);

		std::printf("Mode 1 stability at %d Hz: peak = %.6g, nonfinite = %d\n", rates[r], peak, nans);
		if (nans)
			Fail("Mode 1 stability / mode switch produced NaN/Inf");
		if (peak > 1000)
			Fail("Mode 1 exploded under extreme CV");
	}
}

int main()
{
	const char *const commandKnobs[] = {"Cutoff", "Resonance"};
	for (int mode = 0; mode < 2; ++mode)
		KnobCommandTest::Check<FilterPlugin>(commandKnobs, "Mode", mode, 1);

	TestMode0BitExact();
	TestCableInputs();
	TestKnobFaults();
	TestPendingKnobControls();
	TestProperties();
	TestModeControls();
	TestSelectorHistory(0);
	TestSelectorHistory(1);
	TestFrequencyResponse();
	TestZipper();
	TestStabilityAndRates();
	if (g_fails)
	{
		std::fprintf(stderr, "%d Filter TPT checks failed.\n", g_fails);
		return 1;
	}
	std::printf("All Filter TPT prototype checks passed.\n");
	return 0;
}
