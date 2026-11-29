// SPDX-License-Identifier: GPL-2.0-or-later
#include "VAFilterPlugin.h"
#include "PropertySource.h"
#include "selector-commands.h"
#include "knob-commands.h"
using Spiral::Core::Property;
#include <cassert>
#include <cmath>
#include <fenv.h>
#include <stdint.h>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>

static const int RATE = 44100;
static const int BLOCK = 64;
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int g_fails = 0;
static void Fail(const char *msg)
{
	std::fprintf(stderr, "FAIL: %s\n", msg);
	g_fails++;
}

static void ControlFloat(VAFilterPlugin &p, const char *id, float v)
{
	p.GetChannelHandler()->Set(id, v);
	p.UpdateChannelHandler();
}

static void ControlU(VAFilterPlugin &p, const char *id, unsigned v)
{
	int m = (int)v;
	p.GetChannelHandler()->Set(id, m);
	p.UpdateChannelHandler();
}

static void FillSine(Sample &s, int n, float sr, float hz, float amp, int start=0)
{
	for (int i=0; i<n; i++)
		s.Set(i, amp * sinf(2.0f * (float)M_PI * hz * (float)(start+i) / sr));
}

static int CountNonFinite(VAFilterPlugin &p, int n)
{
	int c=0;
	Sample *s=NULL;
	assert(p.GetOutput(0, &s));
	for (int i=0; i<n; i++)
		if (!std::isfinite((*s)[i])) c++;
	return c;
}

static float MaxAbsOut(VAFilterPlugin &p, int n)
{
	Sample *s=NULL;
	assert(p.GetOutput(0, &s));
	float m=0;
	for (int i=0; i<n; i++)
	{
		float a=fabsf((*s)[i]);
		if (a>m) m=a;
	}
	return m;
}

static void ZeroCV(Sample &c, Sample &q, Sample &g, int n)
{
	for (int i=0; i<n; i++) { c.Set(i, 0); q.Set(i, 0); g.Set(i, 0); }
}

static void Hook(VAFilterPlugin &p, Sample &in, Sample &c, Sample &q, Sample &g)
{
	assert(p.SetInput(0, &in));
	assert(p.SetInput(1, &c));
	assert(p.SetInput(2, &q));
	assert(p.SetInput(3, &g));
}

static void Prepare(VAFilterPlugin &p, Sample &in, Sample &c, Sample &q, Sample &g,
                    unsigned type, unsigned slope, float fc, float res, float gain, float drive)
{
	p.Reset();
	Hook(p, in, c, q, g);
	ControlU(p, "Type", type);
	ControlU(p, "Slope", slope);
	ControlFloat(p, "Cutoff", fc);
	ControlFloat(p, "Resonance", res);
	ControlFloat(p, "Gain", gain);
	ControlFloat(p, "Drive", drive);
}

static double MeasureRms(VAFilterPlugin &p, Sample &in, Sample &c, Sample &q, Sample &g,
                         int sr, int bs, float hz, int settle, int measure)
{
	double sum=0;
	int counted=0, nans=0;
	const int total=settle+measure;
	for (int block=0; block<total; block++)
	{
		FillSine(in, bs, (float)sr, hz, 0.8f, block*bs);
		ZeroCV(c, q, g, bs);
		p.Execute();
		nans += CountNonFinite(p, bs);
		if (block < settle) continue;
		Sample *out=NULL;
		assert(p.GetOutput(0, &out));
		for (int i=0; i<bs; i++)
		{
			const float y=(*out)[i];
			sum += (double)y*(double)y;
			counted++;
		}
	}
	if (nans)
		Fail("frequency-response sweep produced NaN/Inf");
	return counted ? sqrt(sum / counted) : 0;
}

static double PrewarpedOctaveDb(int poles, float fc, float sr)
{
	const double g1 = tan(M_PI * (double)fc / (double)sr);
	const double g2 = tan(M_PI * (2.0 * (double)fc) / (double)sr);
	return -10.0 * log10(1.0 + pow(g2 / g1, 2.0 * poles));
}

static void TestDefaultsAndProperties()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = 8;
	host.SAMPLERATE = 44100;
	VAFilterPlugin fresh;
	fresh.Initialise(&host);
	if (fresh.GetType() != VAFilter::TypeLP)
		Fail("default type is not SVF LP");
	if (fresh.GetSlope() != VAFilter::Slope12)
		Fail("default slope is not 12 dB");

	ControlU(fresh, "Type", VAFilter::TypeNotch);
	ControlU(fresh, "Slope", VAFilter::Slope24);
	ControlFloat(fresh, "Cutoff", 2500.0f);
	ControlFloat(fresh, "Resonance", 2.5f);
	ControlFloat(fresh, "Gain", 6.0f);
	ControlFloat(fresh, "Drive", 1.0f);

	VAFilterPlugin dst;
	dst.Initialise(&host);
	assert(dst.CopyDevice(&fresh));
	if (dst.GetType()!=VAFilter::TypeNotch || dst.GetSlope()!=VAFilter::Slope24
	    || dst.GetCutoff()!=2500.0f || dst.GetGain()!=6.0f)
		Fail("CopyDevice did not round-trip VAFilter settings");

	std::printf("Property test: Copy Type=%u Slope=%u Cutoff=%.1f Gain=%.1f\n",
		dst.GetType(), dst.GetSlope(), dst.GetCutoff(), dst.GetGain());
}

static void TestFrequencyResponse()
{
	HostInfo host = HostInfo();
	host.BUFSIZE = BLOCK;
	host.SAMPLERATE = RATE;
	VAFilterPlugin plugin;
	plugin.Initialise(&host);
	Sample in(BLOCK), c(BLOCK), q(BLOCK), g(BLOCK);
	Hook(plugin, in, c, q, g);
	const int settle = RATE/BLOCK/2, measure = RATE/BLOCK/2;
	const float cuts[] = { 250.0f, 1000.0f, 4000.0f };

	for (unsigned ci=0; ci<3; ci++)
	{
		const float fc = cuts[ci];

		Prepare(plugin, in, c, q, g, VAFilter::TypeLP1, VAFilter::Slope12, fc, 0.707f, 0, 0);
		double lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		double at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		double oct = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc*2.0f, settle, measure);
		double atDb = 20.0*log10((at/(lo+1e-20))+1e-20);
		double octDb = 20.0*log10((oct/(lo+1e-20))+1e-20);
		double expect = PrewarpedOctaveDb(1, fc, (float)RATE);
		std::printf("1-pole LP at %.0f Hz: at cutoff %.2f dB, +1 oct %.2f dB (expect %.2f)\n",
			fc, atDb, octDb, expect);
		if (fabs(atDb + 3.0) > 1.5)
			Fail("1-pole LP is not near -3 dB at cutoff");
		if (fabs(octDb - expect) > 1.5)
			Fail("1-pole LP octave slope does not match prewarped -6 dB/oct");

		Prepare(plugin, in, c, q, g, VAFilter::TypeHP1, VAFilter::Slope12, fc, 0.707f, 0, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc*8.0f, settle, measure);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		atDb = 20.0*log10((at/(lo+1e-20))+1e-20);
		std::printf("1-pole HP at %.0f Hz: at cutoff %.2f dB\n", fc, atDb);
		if (fabs(atDb + 3.0) > 1.5)
			Fail("1-pole HP is not near -3 dB at cutoff");

		Prepare(plugin, in, c, q, g, VAFilter::TypeAP1, VAFilter::Slope12, fc, 0.707f, 0, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		double hi = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc*2.0f, settle, measure);
		std::printf("1-pole AP at %.0f Hz: low/at/2fc rms %.4g %.4g %.4g\n", fc, lo, at, hi);
		if (fabs(20.0*log10((at/(lo+1e-20))+1e-20)) > 1.5
		    || fabs(20.0*log10((hi/(lo+1e-20))+1e-20)) > 1.5)
			Fail("1-pole AP is not flat");

		Prepare(plugin, in, c, q, g, VAFilter::TypeLP, VAFilter::Slope12, fc, 0.70710678f, 0, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		oct = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc*2.0f, settle, measure);
		atDb = 20.0*log10((at/(lo+1e-20))+1e-20);
		octDb = 20.0*log10((oct/(lo+1e-20))+1e-20);
		expect = PrewarpedOctaveDb(2, fc, (float)RATE);
		std::printf("SVF LP 12 dB at %.0f Hz: at cutoff %.2f dB, +1 oct %.2f dB (expect %.2f)\n",
			fc, atDb, octDb, expect);
		if (fabs(atDb + 3.0) > 1.5)
			Fail("SVF LP 12 dB is not near -3 dB at cutoff");
		if (fabs(octDb - expect) > 2.0)
			Fail("SVF LP 12 dB octave slope does not match prewarped -12 dB/oct");

		Prepare(plugin, in, c, q, g, VAFilter::TypeLP, VAFilter::Slope24, fc, 0.70710678f, 0, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		oct = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc*2.0f, settle, measure);
		atDb = 20.0*log10((at/(lo+1e-20))+1e-20);
		octDb = 20.0*log10((oct/(lo+1e-20))+1e-20);
		expect = PrewarpedOctaveDb(4, fc, (float)RATE);
		std::printf("SVF LP 24 dB at %.0f Hz: at cutoff %.2f dB, +1 oct %.2f dB (expect %.2f)\n",
			fc, atDb, octDb, expect);
		if (fabs(atDb + 3.0) > 1.5)
			Fail("SVF LP 24 dB is not near -3 dB at cutoff");
		if (fabs(octDb - expect) > 2.0)
			Fail("SVF LP 24 dB octave slope does not match prewarped -24 dB/oct");

		Prepare(plugin, in, c, q, g, VAFilter::TypeBP, VAFilter::Slope12, fc, 0.70710678f, 0, 0);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		std::printf("SVF BP at %.0f Hz: at cutoff rms %.4g, low rms %.4g\n", fc, at, lo);
		if (at < lo)
			Fail("SVF BP should peak at the cutoff, not below it");

		Prepare(plugin, in, c, q, g, VAFilter::TypeNotch, VAFilter::Slope12, fc, 2.0f, 0, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		atDb = 20.0*log10((at/(lo+1e-20))+1e-20);
		std::printf("SVF Notch at %.0f Hz: at cutoff %.2f dB\n", fc, atDb);
		if (atDb > -20.0)
			Fail("SVF Notch is not deep at the cutoff");

		Prepare(plugin, in, c, q, g, VAFilter::TypePeak, VAFilter::Slope12, fc, 0.70710678f, 6.0f, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		at = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc, settle, measure);
		atDb = 20.0*log10((at/(lo+1e-20))+1e-20);
		std::printf("Peak +6 dB at %.0f Hz: at cutoff %.2f dB\n", fc, atDb);
		if (fabs(atDb - 6.0) > 1.5)
			Fail("band-shelf Peak is not near the requested mid-band gain");

		Prepare(plugin, in, c, q, g, VAFilter::TypeLowShelf, VAFilter::Slope12, fc, 0.70710678f, 6.0f, 0);
		lo = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc/8.0f, settle, measure);
		hi = MeasureRms(plugin, in, c, q, g, RATE, BLOCK, fc*8.0f, settle, measure);
		double shelf = 20.0*log10((lo/(hi+1e-20))+1e-20);
		std::printf("Low shelf +6 dB at %.0f Hz: bass vs treble %.2f dB\n", fc, shelf);
		if (fabs(shelf - 6.0) > 2.0)
			Fail("low shelf bass/treble ratio is not near the requested gain");
	}
}

static void TestStabilitySaturationAndRates()
{
	const int rates[] = { 22050, 44100, 48000, 96000 };
	for (unsigned r=0; r<4; r++)
	{
		HostInfo host = HostInfo();
		host.BUFSIZE = BLOCK;
		host.SAMPLERATE = rates[r];
		VAFilterPlugin plugin;
		plugin.Initialise(&host);
		Sample in(BLOCK), c(BLOCK), q(BLOCK), g(BLOCK);
		Prepare(plugin, in, c, q, g, VAFilter::TypeLP, VAFilter::Slope24, 1000.0f, 20.0f, 0, 2.0f);

		float peak=0;
		int nans=0;
		for (int block=0; block<80; block++)
		{
			FillSine(in, BLOCK, (float)rates[r], 220.0f + (block%16)*40.0f, 0.9f, block*BLOCK);
			for (int i=0; i<BLOCK; i++)
			{
				c.Set(i, (block%2) ? 2.0f : -2.0f);
				q.Set(i, (block%3) ? 1.5f : -1.5f);
				g.Set(i, 0);
			}
			plugin.Execute();
			nans += CountNonFinite(plugin, BLOCK);
			const float m = MaxAbsOut(plugin, BLOCK);
			if (m>peak) peak=m;
		}

		ControlU(plugin, "Type", VAFilter::TypeLadderLP);
		ControlFloat(plugin, "Drive", 4.0f);
		ControlFloat(plugin, "Resonance", 40.0f);
		for (int block=0; block<20; block++)
		{
			FillSine(in, BLOCK, (float)rates[r], 440.0f, 1.0f, block*BLOCK);
			ZeroCV(c, q, g, BLOCK);
			plugin.Execute();
			nans += CountNonFinite(plugin, BLOCK);
			const float m = MaxAbsOut(plugin, BLOCK);
			if (m>peak) peak=m;
		}

		std::printf("Stability at %d Hz: peak = %.5g, nonfinite = %d\n", rates[r], peak, nans);
		if (nans)
			Fail("nonfinite samples at one of the test rates");
		if (peak > 32.0f)
			Fail("output was not bounded under saturation and extreme CV");
	}
}

static void TestSelectorEdits()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	VAFilterPlugin filter;
	filter.Initialise(&host);
	PropertySource panel(&filter, filter.GetChannelHandler());
	panel.Collect();

	const char *labels[] = {"Type", "Slope"};
	const char *keys[] = {"TYPE", "SLOPE"};
	SelectorCommands commands(filter);
	const unsigned counts[] = {VAFilter::TypeCount, 2};
	for (unsigned which = 0; which < 2; ++which)
	{
		commands.Register(labels[which]);
		for (unsigned index = 0; index < counts[which]; ++index)
		{
			char token[32];
			std::sprintf(token, "%u000e-3", index);
			commands.Select(labels[which], token);
			commands.Reject(labels[which], keys[which]);
			filter.UpdateChannelHandler();
			filter.Execute();
			assert((which ? filter.GetSlope() : filter.GetType()) == index);
		}
		const unsigned selected = counts[which] - 1;
		const int field = panel.FindField(keys[which]);
		assert(field >= 0);
		const double bad[] = {-1, 0.5, double(counts[which]), 1e100, -1e100,
		                      std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
		                      -std::numeric_limits<double>::infinity()};
		for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		{
			assert(panel.Set(field, ControlValue(double(selected))));
			if (panel.Set(field, ControlValue(bad[i])))
				Fail("panel accepted an invalid selector");
			filter.GetChannelHandler()->Set(labels[which], bad[i]);
			filter.UpdateChannelHandler();
			filter.Execute();
			if ((which ? filter.GetSlope() : filter.GetType()) != selected)
				Fail("invalid typed channel edit displaced the pending selection");
		}

		ControlU(filter, labels[which], 0);
		filter.Execute();
		SignedProperty valid(DefaultLinearFlags, selected, 0, selected, 1, 1);
		FloatProperty wrong(DefaultLinearFlags, 0, 0, 1, 1, 1);
		filter.SynchronizeProperty(keys[which], &valid);
		filter.SynchronizeProperty(keys[which], &wrong);
		const unsigned char badByte = 255;
		if (filter.GetChannelHandler()->SetDataAt(labels[which], 0, &badByte, 1))
			Fail("channel accepted a partial out-of-range index");
		filter.UpdateChannelHandler();
		filter.Execute();
		if ((which ? filter.GetSlope() : filter.GetType()) != selected)
			Fail("invalid property copy displaced a pending signed selector");

		const char *badText[] = {"1oops", "0.5", "-1", "4294967296", "nan", "inf"};
		for (unsigned named = 0; named < 2; ++named)
		{
			// Start from a different index so losing the valid restore is observable.
			ControlU(filter, labels[which], 0);
			filter.Execute();
			for (unsigned i = 0; i < 1 + sizeof(badText) / sizeof(badText[0]); ++i)
			{
				Description saved;
				saved.Value(1);
				if (!named && which)
					saved.Value(unsigned(VAFilter::TypeLP));
				if (i == 0)
					saved.Value(selected);
				else
					saved.Value(std::string(badText[i - 1]));
				if (named)
					saved.Key(keys[which], "SetProperty");
				Description::Reader reader(saved);
				filter.Apply(reader);
				filter.GetChannelHandler()->FlushChannels();
			}
			filter.UpdateChannelHandler();
			filter.Execute();
			if ((which ? filter.GetSlope() : filter.GetType()) != selected)
				Fail("invalid restored selector displaced a pending patch edit");
		}
	}

	// Both selectors may arrive in one command. A bad sibling must preserve its pending edit.
	Spiral::Panels::DeviceSource hostPanel(&filter);
	std::vector<std::string> arguments(labels, labels + 2);
	filter.GetChannelHandler()->RegisterCommand("topology", 't', arguments);
	filter.GetChannelHandler()->Set("Type", int(VAFilter::TypeHP));
	arguments[0] = "1oops";
	arguments[1] = "0";
	assert(hostPanel.Command("topology", arguments));
	filter.UpdateChannelHandler();
	filter.Execute();
	assert(filter.GetType() == VAFilter::TypeHP && filter.GetSlope() == VAFilter::Slope12);

	filter.GetChannelHandler()->Set("Slope", int(VAFilter::Slope24));
	arguments[0] = "0";
	arguments[1] = "0.99999999999999999999";
	assert(hostPanel.Command("topology", arguments));
	filter.UpdateChannelHandler();
	filter.Execute();
	assert(filter.GetType() == VAFilter::TypeLP1 && filter.GetSlope() == VAFilter::Slope24);
}

static void TestSelectorHistory(unsigned initialType, bool switchType, bool switchSlope, bool invalidEdits)
{
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	VAFilterPlugin filter;
	filter.Initialise(&host);
	SelectorCommands commands(filter);
	commands.Register("Type");
	commands.Register("Slope");
	Sample audio(BLOCK);
	assert(filter.SetInput(0, &audio));
	// A non-unity gain leaves an audible tail in the shelf and peak responses.
	ControlFloat(filter, "Gain", 9.0f);

	for (unsigned epoch = 0; epoch < 3; ++epoch)
	{
		const unsigned type = epoch == 1 && switchType ? (initialType + 1) % VAFilter::TypeCount : initialType;
		const unsigned slope = epoch == 1 && switchSlope ? VAFilter::Slope24 : VAFilter::Slope12;
		VAFilterPlugin reference;
		reference.Initialise(&host);
		assert(reference.SetInput(0, &audio));
		ControlFloat(reference, "Gain", 9.0f);
		ControlU(reference, "Type", type);
		ControlU(reference, "Slope", slope);

		for (unsigned block = 0; block < 4; ++block)
		{
			ChannelHandler *channel = filter.GetChannelHandler();
			if (block == 3)
			{
				channel->Set("Type", int(VAFilter::TypeHP));
				channel->Set("Slope", int(1 - slope));
			}
			if (block == 0 || block == 3)
			{
				channel->Set("Type", int(type));
				channel->Set("Slope", int(slope));
			}
			if (invalidEdits)
			{
				commands.Reject("Type", "TYPE");
				commands.Reject("Slope", "SLOPE");
				channel->Set("Type", -1);
				channel->Set("Slope", 2);
				channel->FlushChannels();
			}
			filter.UpdateChannelHandler();

			audio.Set(0.0f);
			if (block == 1)
				audio.Set(BLOCK - 1, 0.5f);
			filter.Execute();
			reference.Execute();
			Sample *actual, *wanted;
			assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));
			if (block == 2 && std::fabs((*wanted)[0]) < 1e-6f)
				Fail("reference impulse did not leave a ringing tail");
			for (unsigned i = 0; i < BLOCK; ++i)
			{
				if (std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)) != 0)
				{
					Fail("VAFilter selector edit or re-entry changed the ringing history");
					break;
				}
			}
		}
	}
}

static void FillCableBlock(Sample *cables[], unsigned block, float impulse)
{
	for (unsigned i = 0; i < BLOCK; ++i)
	{
		float audio = 0.0f;
		if (block == 0 && i == BLOCK - 1)
			audio = impulse;
		if (block == 3 && i >= BLOCK / 2)
			audio = -0.125f;
		cables[0]->Set(i, audio);
		cables[1]->Set(i, 0.125f);
		cables[2]->Set(i, -0.375f);
		cables[3]->Set(i, 0.125f);
	}
}

static void InjectCableValue(Sample *cables[], unsigned ports, unsigned block, float value, bool reference, bool rejected)
{
	for (unsigned i = 0; i < BLOCK; ++i)
	{
		// One isolated edit, then a burst crossing into the next block.
		const bool inject = (block == 1 && (i == 0 || i == BLOCK / 2 || i >= BLOCK - 2))
		                 || (block == 2 && i < 3);
		if (!inject)
			continue;
		for (unsigned port = 0; port < 4; ++port)
		{
			if (!(ports & (1u << port)))
				continue;
			float sample = value;
			if (reference && rejected)
				sample = 0.0f;
			else if (reference && (port == 1 || port == 2))
			{
				// At this rate and these knob settings, ±16 already reaches the same Hz and Q endpoints.
				sample = value > 0.0f ? 16.0f : -16.0f;
			}
			cables[port]->Set(i, sample);
		}
	}
}

static void TestCableInputs(unsigned type, unsigned slope)
{
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	Sample audio(BLOCK), cutoff(BLOCK), resonance(BLOCK), gain(BLOCK);
	Sample *cables[] = {&audio, &cutoff, &resonance, &gain};
	VAFilterPlugin filter, reference;
	VAFilterPlugin *devices[] = {&filter, &reference};
	for (unsigned d = 0; d < 2; ++d)
	{
		devices[d]->Initialise(&host);
		Prepare(*devices[d], audio, cutoff, resonance, gain, type, slope, 1800, 6, 6, slope ? 0.75f : 0.0f);
	}
	Sample *actual, *wanted;
	assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));

	// Both signs of signaling/quiet NaN, infinity, the cable limit, its neighbor and larger finite values.
	const uint32_t rejected[] = {0x7f800001u, 0x7fc00001u, 0x7f800000u, 0x45800000u, 0x45800001u,
	                             0x49742400u, 0x4b189680u, 0x60ad78ecu, 0x7f7fffffu};
	const float accepted[] = {254.0f, 256.0f, 1023.0f, 1024.0f, nextafterf(4096.0f, 0.0f)};
	const unsigned rejectedCount = sizeof(rejected) / sizeof(rejected[0]);
	const unsigned count = rejectedCount + sizeof(accepted) / sizeof(accepted[0]);
	const int flags = FE_INVALID | FE_OVERFLOW | FE_UNDERFLOW;
	for (unsigned ports = 1; ports < 16; ++ports)
	{
		for (unsigned test = 0; test < 2 * count; ++test)
		{
			const unsigned index = test / 2;
			const bool drop = index < rejectedCount;
			float value;
			if (drop)
			{
				const uint32_t bits = rejected[index] | ((test & 1u) << 31);
				std::memcpy(&value, &bits, sizeof(value));
			}
			else
				value = (test & 1u) ? -accepted[index - rejectedCount] : accepted[index - rejectedCount];

			bool ringing = false;
			bool matches = true;
			int exceptions = 0;
			for (unsigned block = 0; block < 4; ++block)
			{
				FillCableBlock(cables, block, 0.75f);
				InjectCableValue(cables, ports, block, value, true, drop);
				feclearexcept(flags);
				reference.Execute();
				const int expectedUnderflow = fetestexcept(FE_UNDERFLOW);
				InjectCableValue(cables, ports, block, value, false, drop);
				feclearexcept(flags);
				filter.Execute();
				exceptions |= fetestexcept(flags) & ~expectedUnderflow;
				for (unsigned i = 0; i < BLOCK; ++i)
				{
					if (block == 1 && std::fabs((*wanted)[i]) > 1e-6f)
						ringing = true;
					if (!std::isfinite((*wanted)[i]) || std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)))
						matches = false;
				}
			}
			if (!matches || exceptions || (drop && !ringing))
			{
				std::fprintf(stderr, "type=%u slope=%u ports=%u case=%u flags=%d match=%d ring=%d\n",
				             type, slope, ports, test, exceptions, int(matches), int(ringing));
				Fail("VAFilter cable edit changed the output, tail or floating-point status");
			}
		}
	}
}

struct KnobCase
{
	const char *key;
	const char *label;
	float low, high;
	float first, second;
};

static const KnobCase knobs[] = {
	{"CUTOFF", "Cutoff", 20, 20000, 2100, 750},
	{"RESONANCE", "Resonance", 0.25f, 40, 3, 5.5f},
	{"GAIN", "Gain", -24, 24, -7, 0},
	{"DRIVE", "Drive", 0, 8, 1.25f, 0}
};

static float KnobValue(VAFilterPlugin &filter, unsigned knob)
{
	switch (knob)
	{
	case 0: return filter.GetCutoff();
	case 1: return filter.GetResonance();
	case 2: return filter.GetGain();
	default: return filter.GetDrive();
	}
}

static void TestKnobControls()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	VAFilterPlugin filter;
	filter.Initialise(&host);
	ChannelHandler *channel = filter.GetChannelHandler();
	PropertySource panel(&filter, channel);
	panel.Collect();

	for (unsigned i = 0; i < 4; ++i)
	{
		const KnobCase &k = knobs[i];
		const int field = panel.FindField(k.key);
		assert(field >= 0);
		assert(panel.Set(field, ControlValue(double(k.first))));
		const uint64_t signalingBits = UINT64_C(0x7ff0000000000001);
		double signaling;
		std::memcpy(&signaling, &signalingBits, sizeof(signaling));
		const double bad[] = {signaling, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
		                      -std::numeric_limits<double>::infinity(), 1e300, -1e300,
		                      nextafter(double(k.low), -1e100), nextafter(double(k.high), 1e100)};
		feclearexcept(FE_INVALID | FE_OVERFLOW);
		for (unsigned j = 0; j < sizeof(bad) / sizeof(bad[0]); ++j)
		{
			channel->Set(k.label, bad[j]);
			if (panel.Set(field, ControlValue(bad[j])))
				Fail("panel accepted an invalid knob value");
		}
		if (fetestexcept(FE_INVALID | FE_OVERFLOW))
			Fail("invalid panel edit raised a floating-point exception");

		Description patch;
		patch.Value(1).Value(std::string("nan")).Key(k.key, "FloatProperty");
		Description::Reader invalid(patch);
		filter.Apply(invalid);
		channel->FlushChannels();
		filter.UpdateChannelHandler();
		if (KnobValue(filter, i) != k.first)
			Fail("invalid patch displaced a pending panel edit");

		Description saved;
		saved.Value(1).Value(k.second).Key(k.key, "FloatProperty");
		Description::Reader valid(saved);
		filter.Apply(valid);
		channel->Set(k.label, 1e300);
		filter.UpdateChannelHandler();
		if (KnobValue(filter, i) != k.second)
			Fail("invalid channel edit displaced a restored knob");

		assert(panel.Set(field, ControlValue(double(k.low))));
		filter.UpdateChannelHandler();
		if (KnobValue(filter, i) != k.low)
			Fail("lower knob endpoint was rejected");
		assert(panel.Set(field, ControlValue(double(k.high))));
		filter.UpdateChannelHandler();
		if (KnobValue(filter, i) != k.high)
			Fail("upper knob endpoint was rejected");

		if (i == 2 || i == 3)
		{
			Description tiny;
			tiny.Value(1).Value(std::string("-1e-999")).Key(k.key, "FloatProperty");
			Description::Reader restore(tiny);
			filter.Apply(restore);
			filter.UpdateChannelHandler();
			if (KnobValue(filter, i) != (i == 2 ? 0.0f : k.high))
				Fail("patch restore misclassified a negative value that rounds to zero");
		}
	}
}

static void TestKnobHistory(unsigned knob, float bad)
{
	using namespace Spiral::Core;
	HostInfo host = HostInfo();
	host.SAMPLERATE = RATE;
	host.BUFSIZE = BLOCK;
	Sample audio(BLOCK), c(BLOCK), q(BLOCK), g(BLOCK);
	VAFilterPlugin filter, reference;
	VAFilterPlugin *devices[] = {&filter, &reference};
	for (unsigned d = 0; d < 2; ++d)
	{
		devices[d]->Initialise(&host);
		Prepare(*devices[d], audio, c, q, g, knob == 3 ? VAFilter::TypeLadderLP : VAFilter::TypePeak,
		        VAFilter::Slope24, 1400, 4, 6, 0.75f);
	}
	Sample *actual, *wanted;
	assert(filter.GetOutput(0, &actual) && reference.GetOutput(0, &wanted));
	ChannelHandler *channel = filter.GetChannelHandler();
	const KnobCase &k = knobs[knob];
	for (unsigned block = 0; block < 6; ++block)
	{
		audio.Set(0.0f);
		if (block == 0 || block == 4)
			audio.Set(BLOCK - 1, 0.75f);
		const float expected = (block < 3 || block == 5) ? k.first : k.second;
		if (block == 1 || block == 3 || block == 5)
			ControlFloat(reference, k.label, expected);
		reference.Execute();

		feclearexcept(FE_INVALID | FE_OVERFLOW);
		if (block == 1 || block == 5)
			channel->Set(k.label, expected);
		if (block == 3)
		{
			FloatProperty edit(DefaultLinearFlags, expected, k.low, k.high, 0.01f, 1.0f);
			filter.SynchronizeProperty(k.key, &edit);
		}
		if (block >= 1 && block <= 3)
			channel->Set(k.label, bad);
		filter.UpdateChannelHandler();
		filter.Execute();
		float shown;
		assert(channel->Peek(k.label, 0, &shown, sizeof(shown)));
		if (fetestexcept(FE_INVALID | FE_OVERFLOW))
			Fail("invalid knob edit raised a floating-point exception");
		if (block && (shown != expected || KnobValue(filter, knob) != expected))
			Fail("invalid knob edit displaced the last accepted value");
		bool ringing = false;
		for (unsigned i = 0; i < BLOCK; ++i)
		{
			if (std::fabs((*wanted)[i]) > 1e-7f)
				ringing = true;
			if (!std::isfinite((*wanted)[i]) || std::memcmp(&(*actual)[i], &(*wanted)[i], sizeof(float)))
			{
				Fail("invalid knob edit changed the reference audio");
				break;
			}
		}
		if (block == 1 && !ringing)
			Fail("reference impulse must leave a ringing tail");
	}
}

static void TestKnobFaults()
{
	const uint32_t faults[] = {0x7fc00001u, 0x7f800001u, 0x7f800000u, 0x7f7fffffu, 0x60ad78ecu};
	for (unsigned knob = 0; knob < 4; ++knob)
	{
		for (unsigned i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i)
			for (unsigned sign = 0; sign < 2; ++sign)
			{
				const uint32_t bits = faults[i] | (sign << 31);
				float bad;
				std::memcpy(&bad, &bits, sizeof(bad));
				TestKnobHistory(knob, bad);
			}
		TestKnobHistory(knob, nextafterf(knobs[knob].low, -std::numeric_limits<float>::infinity()));
		TestKnobHistory(knob, nextafterf(knobs[knob].high, std::numeric_limits<float>::infinity()));
	}
}

int main()
{
	const char *const commandKnobs[] = {"Cutoff", "Resonance", "Gain", "Drive"};
	for (int type = 0; type < VAFilter::TypeCount; ++type)
		KnobCommandTest::Check<VAFilterPlugin>(commandKnobs, "Type", type, 1);

	TestKnobFaults();
	TestKnobControls();
	for (unsigned type = 0; type < VAFilter::TypeCount; ++type)
		for (unsigned slope = VAFilter::Slope12; slope <= VAFilter::Slope24; ++slope)
			TestCableInputs(type, slope);
	TestSelectorEdits();
	for (unsigned invalid = 0; invalid < 2; ++invalid)
	{
		for (unsigned type = 0; type < VAFilter::TypeCount; ++type)
		{
			TestSelectorHistory(type, true, false, invalid != 0);
			TestSelectorHistory(type, false, true, invalid != 0);
			TestSelectorHistory(type, true, true, invalid != 0);
		}
	}
	TestDefaultsAndProperties();
	TestFrequencyResponse();
	TestStabilitySaturationAndRates();
	if (g_fails)
	{
		std::printf("%d VAFilter TPT checks failed.\n", g_fails);
		return 1;
	}
	std::printf("All VAFilter TPT prototype checks passed.\n");
	return 0;
}
