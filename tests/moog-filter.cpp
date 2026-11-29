#include "MoogFilterPlugin.h"
#include "PropertySource.h"
#include "selector-commands.h"
#include "knob-commands.h"
using Spiral::Core::Property;
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

// Frozen copy of the pre-change Moog Execute() body on this branch,
// including the in==0 state wipe.
static const int GRANULARITY = 10;

struct LegacyRef
{
	float Cutoff, Resonance;
	float fc, f, p, q;
	float b0, b1, b2, b3, b4;
	float t1, t2;

	LegacyRef() :
		Cutoff(0.5f), Resonance(0.0f),
		fc(0.0f), f(0.0f), p(0.0f), q(0.0f),
		b0(0.1f), b1(0.0f), b2(0.0f), b3(0.0f), b4(0.0f),
		t1(0.0f), t2(0.0f)
	{}

	void Clear()
	{
		b0 = b1 = b2 = b3 = b4 = 0.0f;
		t1 = t2 = 0.0f;
	}

	void Process(int bufsize, const float *in, const float *cvCut, const float *cvRes,
	             float *lp, float *bp, float *hp)
	{
		for (int n=0; n<bufsize; n++)
		{
			if (n%GRANULARITY==0)
			{
				fc = (Cutoff+(cvCut?cvCut[n]:0.0f))*0.25f;
				if (fc<0) fc=0;
				q = 1.0f - fc;
				p = fc + 0.8f * fc * q;
				f = p + p - 1.0f;
				float Q = ((Resonance+(cvRes?cvRes[n]:0.0f))*6)-3.0f;
				q = Q + (1.0f + 0.5f * q * (1.0f - q + 5.6f * q * q));
			}

			float x = in[n];
			if (x == 0)
			{
				Clear();
				lp[n]=0; bp[n]=0; hp[n]=0;
			}
			else
			{
				x -= q * b4;
				if (x>1) x=1;
				if (x<-1) x=-1;
				t1 = b1; b1 = (x + b0) * p - b1 * f;
				t2 = b2; b2 = (b1 + t1) * p - b2 * f;
				t1 = b3; b3 = (b2 + t2) * p - b3 * f;
				     b4 = (b3 + t1) * p - b4 * f;
				b4 = b4 - b4 * b4 * b4 * 0.166667f;
				b0 = x;
				lp[n]=b4;
				bp[n]=(x-b4);
				hp[n]=3.0f * (b3 - b4);
			}
		}
	}
};

static int g_fails = 0;

static void Fail(const char *msg)
{
	std::fprintf(stderr, "FAIL: %s\n", msg);
	g_fails++;
}

static void ControlFloat(MoogFilterPlugin &p, const char *id, float v)
{
	p.GetChannelHandler()->Set(id, v);
	p.UpdateChannelHandler();
}

static void ControlMode(MoogFilterPlugin &p, unsigned mode)
{
	int m = (int)mode;
	p.GetChannelHandler()->Set("Mode", m);
	p.UpdateChannelHandler();
}

static void FillSine(Sample &s, int n, float sr, float hz, float amp)
{
	for (int i=0; i<n; i++)
		s.Set(i, amp * sinf(2.0f * 3.141592654f * hz * (float)i / sr));
}

static int CountNonFinite(Sample *s, int n)
{
	int c=0;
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
	const int SR=44100, BS=64;
	HostInfo host = HostInfo();
	host.BUFSIZE = BS;
	host.SAMPLERATE = SR;

	MoogFilterPlugin plugin;
	plugin.Initialise(&host);
	if (plugin.GetMode() != 0) Fail("new instance default Mode is not 0");

	Sample in(BS), cvC(BS), cvR(BS);
	assert(plugin.SetInput(0, &in));
	assert(plugin.SetInput(1, &cvC));
	assert(plugin.SetInput(2, &cvR));

	struct Case { float cut, res; int useCV; const char *name; } cases[] = {
		{0.5f, 0.0f, 0, "mid/no-res"},
		{0.5f, 0.8f, 0, "mid/high-res"},
		{0.0f, 0.0f, 0, "cut0"},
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
				FillSine(in, BS, (float)SR, 220.0f + 40.0f*block, 0.7f);
			else
				for (int i=0; i<BS; i++) in.Set(i, 0.0f);
			if (cases[c].useCV)
			{
				for (int i=0; i<BS; i++)
				{
					cvC.Set(i, 0.05f * sinf(0.01f * (block*BS+i)));
					cvR.Set(i, 0.02f);
				}
			}
			else
			{
				for (int i=0; i<BS; i++) { cvC.Set(i, 0.0f); cvR.Set(i, 0.0f); }
			}

			// Compare the first driven sample after an isolated silence wipe with the original ladder.
			if (block == 8)
				in.Set(BS / 2, -0.0f);

			plugin.Execute();
			std::vector<float> lp(BS), bp(BS), hp(BS), inv(BS), ic(BS), ir(BS);
			for (int i=0; i<BS; i++)
			{
				inv[i]=in[i]; ic[i]=cvC[i]; ir[i]=cvR[i];
			}
			ref.Process(BS, &inv[0], &ic[0], &ir[0], &lp[0], &bp[0], &hp[0]);

			Sample *ol=NULL, *ob=NULL, *oh=NULL;
			assert(plugin.GetOutput(0, &ol));
			assert(plugin.GetOutput(1, &ob));
			assert(plugin.GetOutput(2, &oh));
			for (int i=0; i<BS; i++)
			{
				float e0=fabsf((*ol)[i]-lp[i]);
				float e1=fabsf((*ob)[i]-bp[i]);
				float e2=fabsf((*oh)[i]-hp[i]);
				if (e0>maxErr) maxErr=e0;
				if (e1>maxErr) maxErr=e1;
				if (e2>maxErr) maxErr=e2;
				compared++;
				if (e0!=0.0f || e1!=0.0f || e2!=0.0f)
				{
					if (g_fails < 8)
						std::fprintf(stderr, "FAIL: Mode 0 mismatch case %s block %d n %d lp %g vs %g\n",
							cases[c].name, block, i, (*ol)[i], lp[i]);
					g_fails++;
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

	MoogFilterPlugin fresh;
	fresh.Initialise(&host);
	if (fresh.GetMode()!=0 || fresh.GetCutoff()!=0.5f || fresh.GetResonance()!=0.0f)
		Fail("default property values");

	ControlFloat(fresh, "Cutoff", 0.25f);
	ControlFloat(fresh, "Resonance", 0.75f);
	std::map<std::string, Property *> oldMap;
	fresh.DuplicateProperties(oldMap);
	oldMap.erase("MODE");

	MoogFilterPlugin fromOld;
	fromOld.Initialise(&host);
	assert(fromOld.LoadProperties(oldMap));
	if (fromOld.GetCutoff()!=0.25f || fromOld.GetResonance()!=0.75f)
		Fail("v1 property map did not restore cutoff/resonance");
	if (fromOld.GetMode()!=0)
		Fail("new instance loaded from a map without MODE must stay Mode 0");

	MoogFilterPlugin src;
	src.Initialise(&host);
	ControlFloat(src, "Cutoff", 0.4f);
	ControlFloat(src, "Resonance", 0.6f);
	ControlMode(src, 1);
	MoogFilterPlugin dst;
	dst.Initialise(&host);
	assert(dst.CopyDevice(&src));
	if (dst.GetMode()!=1 || dst.GetCutoff()!=0.4f || dst.GetResonance()!=0.6f)
		Fail("CopyDevice did not round-trip Mode 1");

	for (std::map<std::string, Property *>::iterator it=oldMap.begin(); it!=oldMap.end(); ++it)
		delete it->second;

	std::printf("Property test: v1 load Mode=%u (expect 0), CopyDevice Mode=%u\n",
		fromOld.GetMode(), dst.GetMode());
}

static float MappedHz(float cut, float sr)
{
	if (cut<0) cut=0;
	if (cut>1) cut=1;
	return 20.0f * powf((0.49f * sr)/20.0f, cut);
}

static void TestMode1Sanity()
{
	const int SR=44100, BS=64;
	HostInfo host = HostInfo();
	host.BUFSIZE = BS;
	host.SAMPLERATE = SR;

	MoogFilterPlugin plugin;
	plugin.Initialise(&host);
	ControlMode(plugin, 1);
	if (plugin.GetMode()!=1) Fail("Mode 1 did not stick");

	Sample in(BS);
	assert(plugin.SetInput(0, &in));

	ControlFloat(plugin, "Cutoff", 1.0f);
	ControlFloat(plugin, "Resonance", 1.0f);
	plugin.Reset();
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Cutoff", 1.0f);
	ControlFloat(plugin, "Resonance", 1.0f);
	int nanCount=0;
	float peak=0;
	for (int block=0; block<200; block++)
	{
		FillSine(in, BS, (float)SR, 1000.0f, 0.9f);
		plugin.Execute();
		Sample *ol=NULL, *ob=NULL, *oh=NULL;
		assert(plugin.GetOutput(0, &ol));
		assert(plugin.GetOutput(1, &ob));
		assert(plugin.GetOutput(2, &oh));
		nanCount += CountNonFinite(ol, BS)+CountNonFinite(ob, BS)+CountNonFinite(oh, BS);
		float m=MaxAbs(ol, BS);
		if (m>peak) peak=m;
	}
	std::printf("Mode 1 max-res/high-cut driven: peak LP = %.6g, nonfinite = %d\n", peak, nanCount);
	if (nanCount) Fail("Mode 1 produced NaN/Inf at max resonance / high cutoff");
	if (peak > 20.0f) Fail("Mode 1 peak exploded at max resonance / high cutoff");

	const float cut = 0.55f;
	const float expectHz = MappedHz(cut, (float)SR);
	plugin.Reset();
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Cutoff", cut);
	ControlFloat(plugin, "Resonance", 1.0f);

	const int total = SR * 2;
	std::vector<float> rec;
	rec.reserve(total);
	int produced = 0;
	while (produced < total)
	{
		for (int i=0; i<BS; i++)
		{
			int idx = produced + i;
			in.Set(i, (idx==0) ? 0.01f : 0.0f);
		}
		plugin.Execute();
		Sample *ol=NULL;
		assert(plugin.GetOutput(0, &ol));
		nanCount += CountNonFinite(ol, BS);
		for (int i=0; i<BS && produced<total; i++, produced++)
			rec.push_back((*ol)[i]);
	}

	const int start = SR/2;
	int crosses=0;
	for (int i=start+1; i<(int)rec.size(); i++)
	{
		if ((rec[i-1] < 0.0f && rec[i] >= 0.0f) || (rec[i-1] > 0.0f && rec[i] <= 0.0f))
			crosses++;
	}
	float dur = (float)((int)rec.size()-start) / (float)SR;
	float measHz = (dur>0) ? (0.5f * crosses / dur) : 0.0f;
	float latePeak=0;
	int lateNans=0;
	for (int i=start; i<(int)rec.size(); i++)
	{
		if (!std::isfinite(rec[i])) lateNans++;
		float a=fabsf(rec[i]);
		if (a>latePeak) latePeak=a;
	}
	std::printf("Mode 1 self-osc: mapped cutoff = %.3f Hz, measured = %.3f Hz, late peak = %.6g, late nonfinite = %d\n",
		expectHz, measHz, latePeak, lateNans);
	if (lateNans) Fail("Mode 1 self-osc produced NaN/Inf");
	if (latePeak < 0.05f) Fail("Mode 1 did not self-oscillate at max resonance");
	if (latePeak > 20.0f) Fail("Mode 1 self-osc peak exploded");
	float rel = (expectHz>0) ? fabsf(measHz-expectHz)/expectHz : 1;
	std::printf("Mode 1 self-osc relative freq error = %.2f%%\n", rel*100.0f);
	if (rel > 0.25f) Fail("Mode 1 self-osc frequency is far from the mapped cutoff");

	plugin.Reset();
	ControlMode(plugin, 0);
	ControlFloat(plugin, "Cutoff", 0.5f);
	ControlFloat(plugin, "Resonance", 0.9f);
	FillSine(in, BS, (float)SR, 220.0f, 0.8f);
	plugin.Execute();
	for (int i=0; i<BS; i++) in.Set(i, 0.0f);
	plugin.Execute();
	Sample *ol=NULL;
	assert(plugin.GetOutput(0, &ol));
	float m0sil = MaxAbs(ol, BS);
	std::printf("Mode 0 silence wipe peak after zero input = %.10g\n", m0sil);
	if (m0sil != 0.0f) Fail("Mode 0 silence wipe was removed");

	plugin.Reset();
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Cutoff", cut);
	ControlFloat(plugin, "Resonance", 1.0f);
	in.Set(0, 0.01f);
	for (int i=1; i<BS; i++) in.Set(i, 0.0f);
	plugin.Execute();
	for (int i=0; i<BS; i++) in.Set(i, 0.0f);
	plugin.Execute();
	assert(plugin.GetOutput(0, &ol));
	float m1sil = MaxAbs(ol, BS);
	std::printf("Mode 1 residual peak on silent input (no wipe) = %.6g\n", m1sil);
	if (m1sil == 0.0f) Fail("Mode 1 appears to wipe state on silence");
}

static void TestTPTMultimodeOutputs()
{
	const unsigned sampleRate = 48000;
	const unsigned frames = 64;
	const float cutoff = logf(0.25f * sampleRate / 20.0f) / logf(0.49f * sampleRate / 20.0f);
	HostInfo host = HostInfo();
	host.SAMPLERATE = sampleRate;
	host.BUFSIZE = frames;
	MoogFilterPlugin plugin;
	plugin.Initialise(&host);
	ControlMode(plugin, 1);
	ControlFloat(plugin, "Cutoff", cutoff);
	ControlFloat(plugin, "Resonance", 0.0f);
	Sample input(frames);
	assert(plugin.SetInput(0, &input));

	// At fs/4 each pole averages two samples. The BP and HP impulse responses
	// follow from two lowpasses and two highpasses, or four highpasses.
	const float expectedBP[frames] = {1.0f / 16, 0, -2.0f / 16, 0, 1.0f / 16};
	const float expectedHP[frames] = {1.0f / 16, -4.0f / 16, 6.0f / 16, -4.0f / 16, 1.0f / 16};
	for (unsigned n = 0; n < frames; ++n)
		input.Set(n, n == 0 ? 1.0f : 0.0f);

	plugin.Execute();
	Sample *bp = NULL;
	Sample *hp = NULL;
	assert(plugin.GetOutput(1, &bp));
	assert(plugin.GetOutput(2, &hp));

	for (unsigned n = 0; n < frames; ++n)
	{
		if (!(fabsf((*bp)[n] - expectedBP[n]) <= 0.000002f))
		{
			Fail("TPT band-pass impulse response at quarter sample rate");
			break;
		}
	}

	for (unsigned n = 0; n < frames; ++n)
	{
		if (!(fabsf((*hp)[n] - expectedHP[n]) <= 0.000002f))
		{
			Fail("TPT high-pass impulse response at quarter sample rate");
			break;
		}
	}

	// With feedback the steady ladder drive differs from the external DC input.
	ControlFloat(plugin, "Resonance", 0.5f);
	for (unsigned n = 0; n < frames; ++n)
		input.Set(n, 0.25f);

	for (unsigned block = 0; block < 16; ++block)
		plugin.Execute();

	if (!(fabsf((*bp)[frames - 1]) <= 0.000002f && fabsf((*hp)[frames - 1]) <= 0.000002f))
		Fail("TPT band-pass and high-pass must reject DC with resonance");
}

static void TestRejectedInput(unsigned mode, int inputPort, float invalid)
{
	const int frames = 32;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = frames;
	Sample audio(frames), cutoffCV(frames), emphasisCV(frames);
	Sample *inputs[] = {&audio, &cutoffCV, &emphasisCV};
	MoogFilterPlugin filter, reference;
	MoogFilterPlugin *filters[] = {&filter, &reference};
	for (int i = 0; i < 2; ++i)
	{
		filters[i]->Initialise(&host);
		ControlMode(*filters[i], mode);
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

		filter.Execute();
		for (int port = 0; port < 3; ++port)
		{
			Sample *actual = NULL, *expected = NULL;
			assert(filter.GetOutput(port, &actual));
			assert(reference.GetOutput(port, &expected));
			nonfinite += CountNonFinite(actual, frames);
			for (int n = 0; n < frames; ++n)
				if (std::memcmp(&(*actual)[n], &(*expected)[n], sizeof(float)) != 0) ++mismatches;
		}
	}

	if (nonfinite || mismatches)
	{
		std::fprintf(stderr, "Mode %u input %d = %.9g: %d nonfinite outputs, %d differ from zero-input reference\n",
		             mode, inputPort, invalid, nonfinite, mismatches);
		Fail("a rejected input must behave like zero on the affected port");
	}
}

static void WriteKnob(MoogFilterPlugin &filter, Spiral::Data::PropertySource *panel,
                      const char *channel, int field, float value)
{
	if (panel)
		panel->Set(field, Spiral::Data::ControlValue(double(value)));
	else
		filter.GetChannelHandler()->Set(channel, value);
}

static void TestRejectedKnobs(unsigned mode, unsigned badMask, float invalid, bool usePanel)
{
	const unsigned frames = 32;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = frames;
	MoogFilterPlugin filter, reference;
	filter.Initialise(&host);
	reference.Initialise(&host);
	ControlMode(filter, mode);
	ControlMode(reference, mode);

	Sample audio(frames), cutoffCV(frames), emphasisCV(frames);
	Sample *inputs[] = {&audio, &cutoffCV, &emphasisCV};
	for (int port = 0; port < 3; ++port)
	{
		assert(filter.SetInput(port, inputs[port]));
		assert(reference.SetInput(port, inputs[port]));
	}

	Spiral::Data::PropertySource panel(&filter, filter.GetChannelHandler());
	panel.Collect();
	const int fields[] = {panel.FindField("CUTOFF"), panel.FindField("RESONANCE")};
	assert(fields[0] >= 0 && fields[1] >= 0);
	const char *knobs[] = {"Cutoff", "Resonance"};
	float accepted[] = {0.5f, 0.0f};
	const float writes[][2] = {{0.5f, 0.0f}, {0.375f, 0.75f}, {0.875f, 0.25f},
	                           {0.625f, 1.0f}, {0.25f, 0.5f}, {1.0f, 0.0f},
	                           {0.5f, 0.75f}, {0.0f, 1e-18f}, {0.5f, 0.75f},
	                           {std::numeric_limits<float>::denorm_min(), -0.0f}, {0.5f, 0.75f}};
	unsigned nonfinite = 0;
	unsigned mismatches = 0;
	unsigned badReadbacks = 0;

	for (unsigned block = 0; block < sizeof(writes) / sizeof(writes[0]); ++block)
	{
		// Block 2 delivers a valid edit and then a bad edit before either can render.
		// Block 3 repeats the fault while the other knob remains live.
		const bool endpointEdit = block == 7 || block == 9;
		const bool fault = block == 0 || block == 2 || block == 3;
		for (unsigned k = 0; k < 2; ++k)
		{
			const bool reject = fault && (badMask & (1u << k));
			if (!reject || block == 2)
			{
				accepted[k] = writes[block][k];
				if (endpointEdit && !usePanel)
				{
					using namespace Spiral::Core;
					FloatProperty edit(DefaultLinearFlags, accepted[k], 0, 1, 0.001f, 0.01f);
					filter.SynchronizeProperty(k ? "RESONANCE" : "CUTOFF", &edit);
				}
				else
					WriteKnob(filter, usePanel ? &panel : NULL, knobs[k], fields[k], accepted[k]);
			}

			if (reject)
				WriteKnob(filter, usePanel ? &panel : NULL, knobs[k], fields[k], invalid);

			reference.GetChannelHandler()->Set(knobs[k], accepted[k]);
		}

		const float drive = mode == 1 && (block == 2 || block == 3 || endpointEdit) ? 0.0f : 0.4f;
		audio.Set(drive);
		cutoffCV.Set(0.1f);
		emphasisCV.Set(-0.05f);
		// A patch flush can run between a panel edit and the audio callback.
		if (endpointEdit && usePanel)
			filter.GetChannelHandler()->FlushChannels();
		filter.UpdateChannelHandler();
		reference.UpdateChannelHandler();
		filter.Execute();
		reference.Execute();
		badReadbacks += filter.GetCutoff() != accepted[0] || filter.GetResonance() != accepted[1];
		panel.Refresh();
		for (unsigned k = 0; k < 2; ++k)
		{
			Spiral::Data::ControlValue shown;
			assert(panel.Get(fields[k], shown));
			badReadbacks += shown.number != double(accepted[k]);
		}

		for (int port = 0; port < 3; ++port)
		{
			Sample *actual = NULL, *expected = NULL;
			assert(filter.GetOutput(port, &actual));
			assert(reference.GetOutput(port, &expected));
			if (mode && (block == 2 || endpointEdit) && port == 0 && MaxAbs(expected, frames) == 0.0f)
				Fail("TPT reference must ring during the pending knob edits");

			nonfinite += CountNonFinite(actual, frames);
			for (unsigned n = 0; n < frames; ++n)
				mismatches += std::memcmp(&(*actual)[n], &(*expected)[n], sizeof(float)) != 0;
		}
	}

	if (nonfinite || mismatches || badReadbacks)
	{
		std::fprintf(stderr, "Mode %u knob mask %u panel %d = %.9g: %u nonfinite outputs, %u mismatches, %u bad readbacks\n",
		             mode, badMask, usePanel, invalid, nonfinite, mismatches, badReadbacks);
		Fail("a rejected knob write must preserve the last accepted setting and filter history");
	}
}

static void CheckPendingMode(Spiral::Core::ChannelHandler &channels, int expected)
{
	int pending = -1;
	assert(channels.Peek("Mode", 0, &pending, sizeof(pending)));
	if (pending != expected)
		Fail("invalid input replaced the pending selector before delivery");
}

static void TestModeControls()
{
	using namespace Spiral::Core;
	using namespace Spiral::Data;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = 32;
	MoogFilterPlugin filter;
	filter.Initialise(&host);
	PropertySource panel(&filter, filter.GetChannelHandler());
	panel.Collect();
	const int field = panel.FindField("MODE");
	assert(field >= 0);
	const double bad[] = {-1.0, -0.25, 0.25, 0.5, 0.75, 1.25, 2.0, 1e100, -1e100,
	                      std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
	                      -std::numeric_limits<double>::infinity()};
	const char *badText[] = {"", "invalid", "1oops", "0oops", "1e-9999"};

	ChannelHandler *channels = filter.GetChannelHandler();
	std::vector<std::string> args(1, "Mode");
	channels->RegisterCommand("test_mode", 'm', args);
	for (int selection = 1; selection >= 0; --selection)
	{
		channels->Set("Mode", selection);
		const unsigned invalid = 0xffffffffu;
		if (channels->SetDataAt("Mode", 0, &invalid, 1))
			Fail("partial invalid selector edit displaced the pending selection");

		CheckPendingMode(*channels, selection);
		for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		{
			channels->Set("Mode", bad[i]);
			CheckPendingMode(*channels, selection);
		}

		channels->Set("Mode", std::numeric_limits<float>::denorm_min());
		CheckPendingMode(*channels, selection);
		(channels->SetString)("Mode", "");
		CheckPendingMode(*channels, selection);
		if (sizeof(long) > sizeof(int))
		{
			channels->Set("Mode", static_cast<long>(0x100000000LL + (1 - selection)));
			CheckPendingMode(*channels, selection);
		}

		const int invalidCommand = 255;
		CommandRingBuffer::Command command("test_mode", "i",
			reinterpret_cast<const char *>(&invalidCommand), sizeof(invalidCommand));
		assert(channels->SendCommand(command));
		filter.UpdateChannelHandler();
		if (filter.GetMode() != static_cast<unsigned>(selection))
			Fail("invalid channel or command edit displaced the pending selection");

		const float wrongType = selection ? 0.0f : std::numeric_limits<float>::denorm_min();
		CommandRingBuffer::Command mistyped("test_mode", "f", reinterpret_cast<const char *>(&wrongType), sizeof(wrongType));
		assert(channels->SendCommand(mistyped));
		filter.UpdateChannelHandler();
		if (filter.GetMode() != static_cast<unsigned>(selection))
			Fail("mistyped command changed the pending selection");

		ControlMode(filter, 1 - selection);
		UnsignedProperty edit(DefaultLinearFlags, selection, 0, 1, 1, 1);
		filter.SynchronizeProperty("MODE", &edit);
		channels->Set("Mode", 255);
		filter.UpdateChannelHandler();
		filter.Execute();
		if (filter.GetMode() != static_cast<unsigned>(selection))
			Fail("invalid channel write displaced a valid property edit");
	}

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
				savedPatch.Value(1);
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

static void TestInvalidMode(unsigned mode)
{
	const unsigned frames = 32;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 48000;
	host.BUFSIZE = frames;
	MoogFilterPlugin filter, reference;
	filter.Initialise(&host);
	SelectorCommands commands(filter);
	commands.Register("Mode");
	reference.Initialise(&host);
	Sample input(frames);
	assert(filter.SetInput(0, &input) && reference.SetInput(0, &input));

	const unsigned invalid[] = {2, 3, 255, 65536, 0x7fffffffu, 0x80000000u, 0xffffffffu};
	const unsigned count = sizeof(invalid) / sizeof(invalid[0]);
	unsigned audioErrors = 0;
	unsigned modeErrors = 0;
	bool heardTail = false;

	for (unsigned block = 0; block < count + 5; ++block)
	{
		// Reject a bad startup request, excite the ladder, then corrupt a live selector.
		const unsigned expected = block == 0 ? 0 : block >= count + 3 ? 1 - mode : mode;
		const bool fault = block == 0 || (block >= 2 && block < count + 2);
		unsigned request = fault ? invalid[block == 0 ? 0 : block - 2] : expected;
		if (!fault)
		{
			// A later rejected edit must leave this block's pending selection intact.
			commands.Select("Mode", expected ? "0x1p0" : "-0.0");
			request = 255;
		}

		commands.Reject("Mode", "MODE");
		ControlMode(filter, request);
		ControlMode(reference, expected);
		// Keep Classic above its exact-zero wipe while the excited ladder decays.
		input.Set(block < 2 ? 0.25f : mode ? 0.0f : 0.0001f);
		filter.Execute();
		reference.Execute();

		int readback = -1;
		assert(filter.GetChannelHandler()->Peek("Mode", 0, &readback, sizeof(readback)));
		modeErrors += filter.GetMode() != expected || readback != static_cast<int>(expected);
		for (unsigned port = 0; port < 3; ++port)
		{
			Sample *actual, *wanted;
			assert(filter.GetOutput(port, &actual) && reference.GetOutput(port, &wanted));
			for (unsigned n = 0; n < frames; ++n)
			{
				audioErrors += std::memcmp(&(*actual)[n], &(*wanted)[n], sizeof(float)) != 0;
				if (block == 2 && port == 0 && std::fabs((*wanted)[n]) > 0.0001f)
					heardTail = true;
			}
		}
	}

	if (audioErrors || modeErrors || !heardTail)
	{
		std::fprintf(stderr, "Invalid selector in mode %u: %u output mismatches, %u readback errors\n",
		             mode, audioErrors, modeErrors);
		Fail("invalid selector must preserve the active ladder and its history");
	}
}

static void TestModeSwitch(unsigned returnMode)
{
	const int frames = 64;
	HostInfo host = HostInfo();
	host.SAMPLERATE = 44100;
	host.BUFSIZE = frames;

	MoogFilterPlugin filter;
	MoogFilterPlugin reference;
	filter.Initialise(&host);
	reference.Initialise(&host);
	reference.Reset();
	ControlMode(filter, returnMode);
	ControlMode(reference, returnMode);

	Sample input(frames);
	assert(filter.SetInput(0, &input));
	assert(reference.SetInput(0, &input));

	input.Set(0.5f);
	filter.Execute();

	// Keep Classic's exact-zero wipe from erasing the TPT history under test.
	ControlMode(filter, 1 - returnMode);
	input.Set(returnMode == 1 ? 0.25f : 0.0f);
	filter.Execute();

	ControlMode(filter, returnMode);
	input.Set(0.0001f);
	if (returnMode == 1)
		input.Set(0, 0.0f);

	filter.Execute();
	reference.Execute();

	for (int port = 0; port < 3; ++port)
	{
		Sample *actual = NULL;
		Sample *expected = NULL;
		assert(filter.GetOutput(port, &actual));
		assert(reference.GetOutput(port, &expected));

		for (int n = 0; n < frames; ++n)
		{
			if ((*actual)[n] != (*expected)[n])
			{
				std::fprintf(stderr, "Mode %u re-entry, port %d sample %d: %g, expected %g\n",
				             returnMode, port, n, (*actual)[n], (*expected)[n]);
				Fail("mode switch must start with cleared filter history");
				return;
			}
		}
	}
}

int main()
{
	const char *const commandKnobs[] = {"Cutoff", "Resonance"};
	for (int mode = 0; mode < 2; ++mode)
		KnobCommandTest::Check<MoogFilterPlugin>(commandKnobs, "Mode", mode, 3);

	TestMode0BitExact();
	TestProperties();
	TestMode1Sanity();
	TestTPTMultimodeOutputs();

	const float magnitudes[] = {std::numeric_limits<float>::infinity(),
	                            1e7f, 1e20f, std::numeric_limits<float>::max()};

	for (unsigned mode = 0; mode < 2; ++mode)
	{
		for (int port = 0; port < 3; ++port)
		{
			TestRejectedInput(mode, port, std::numeric_limits<float>::quiet_NaN());
			for (unsigned i = 0; i < sizeof(magnitudes) / sizeof(magnitudes[0]); ++i)
			{
				TestRejectedInput(mode, port, magnitudes[i]);
				TestRejectedInput(mode, port, -magnitudes[i]);
			}
		}
	}

	// Classic cutoff can destabilize the feedback well below the general input limit.
	TestRejectedInput(0, 1, 1.51f);  // With the knob at 0.5, this exceeds knob plus full-scale CV.
	TestRejectedInput(0, 1, 32.0f);
	TestRejectedInput(0, 1, 1e6f);
	TestRejectedInput(0, 1, 9999999.0f);

	// A TPT drive spike also needs headroom for the integrators and output taps.
	TestRejectedInput(1, 0, 4096.0f);
	TestRejectedInput(1, 0, -4096.0f);
	TestRejectedInput(1, 0, 9999999.0f);
	TestRejectedInput(1, 0, -9999999.0f);

	const float badKnobs[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::signaling_NaN(),
	                          std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
	                          nextafterf(0.0f, -1.0f), nextafterf(1.0f, 2.0f), 32.0f, -32.0f,
	                          1e6f, -1e6f, 1e7f, -1e7f, 1e20f, -1e20f,
	                          std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};
	for (unsigned mode = 0; mode < 2; ++mode)
	{
		for (unsigned mask = 1; mask <= 3; ++mask)
		{
			for (unsigned i = 0; i < sizeof(badKnobs) / sizeof(badKnobs[0]); ++i)
			{
				TestRejectedKnobs(mode, mask, badKnobs[i], false);
				TestRejectedKnobs(mode, mask, badKnobs[i], true);
			}
		}
	}

	TestModeControls();
	TestInvalidMode(0);
	TestInvalidMode(1);
	TestModeSwitch(0);
	TestModeSwitch(1);
	if (g_fails)
	{
		std::fprintf(stderr, "%d check(s) failed\n", g_fails);
		return 1;
	}
	std::printf("All Moog prototype checks passed.\n");
	return 0;
}
