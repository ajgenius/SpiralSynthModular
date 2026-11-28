// SPDX-License-Identifier: GPL-2.0-or-later
#include "VAFilterPlugin.h"
#include "PropertySource.h"
using Spiral::Core::Property;
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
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

int main()
{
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
