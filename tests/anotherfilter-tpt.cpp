// SPDX-License-Identifier: GPL-2.0-or-later
#include "AnotherFilterPlugin.h"
#include "selector-commands.h"
#include "Controls.h"
#include "JSON.h"
#include "../libs/libSpiralPanels/include/Panel.h"
#include <fenv.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

class Rig
{
public:
	Rig(unsigned rate, unsigned frames) : host(), audio(frames), cutoffCV(frames), resonanceCV(frames)
	{
		host.SAMPLERATE = rate;
		host.BUFSIZE = frames;
		device.Initialise(&host);
		assert(device.SetInput(0, &audio));
		assert(device.SetInput(1, &cutoffCV));
		assert(device.SetInput(2, &resonanceCV));
	}

	void SetMode(unsigned mode)
	{
		device.GetChannelHandler()->Set("Mode", static_cast<int>(mode));
	}

	void SetKnob(const char *name, float value)
	{
		device.GetChannelHandler()->Set(name, value);
	}

	void AssertKnob(const char *name, float expected)
	{
		const float value = std::strcmp(name, "Cutoff") == 0 ? device.GetCutoff() : device.GetResonance();
		assert(std::memcmp(&value, &expected, sizeof(expected)) == 0);
	}

	void SetInput(unsigned n, float x, float c, float r)
	{
		audio.Set(n, x);
		cutoffCV.Set(n, c);
		resonanceCV.Set(n, r);
	}

	void SetFirstVoiceCable(unsigned port, unsigned n, float value)
	{
		Sample *cables[] = {&audio, &cutoffCV, &resonanceCV};
		cables[port]->Set(n, value);
	}

	void Render()
	{
		device.UpdateChannelHandler();
		device.Execute();
	}

	float Output(unsigned n, unsigned = 0)
	{
		Sample *buffer = NULL;
		assert(device.GetOutput(0, &buffer));
		return (*buffer)[n];
	}

	AnotherFilterPlugin device;

private:
	HostInfo host;
	Sample audio, cutoffCV, resonanceCV;
};

using namespace Spiral::Core;

static const unsigned voiceCount = 1;

static const unsigned frames = 64;

static void Silence(Rig &rig)
{
	for (unsigned n = 0; n < frames; ++n)
		rig.SetInput(n, 0, 0, 0);
}

static void TestImpulse(unsigned rate, float cutoff, float resonance)
{
	Rig rig(rate, frames);
	rig.SetMode(1);
	rig.SetKnob("Cutoff", cutoff);
	rig.SetKnob("Resonance", resonance);

	// Independent direct-form reference. The pole pair comes from the
	// Classic recurrence. Trapezoidal low-pass integration adds two zeros at -1.
	const double w = 2.0 * 3.141592653589793 * (1.0 + 10000.0 * cutoff) / rate;
	const double radius = 1.0 - w / (20.0 * resonance + w + 1.0 / (1.0 + w));
	const double b1 = 2.0 * radius * std::cos(w);
	const double b2 = radius * radius;
	const double gain = 0.3 * (1.0 - b1 + b2) / 4.0;
	double y1 = 0, y2 = 0;
	for (unsigned block = 0; block < 32; ++block)
	{
		Silence(rig);
		if (block == 0)
			rig.SetInput(0, 0.125f, 0, 0);
		rig.Render();
		for (unsigned n = 0; n < frames; ++n)
		{
			const unsigned t = block * frames + n;
			const double numerator = t == 1 ? 0.25 : (t == 0 || t == 2 ? 0.125 : 0);
			const double expected = gain * numerator + b1 * y1 - b2 * y2;
			assert(std::fabs(rig.Output(n) - expected) < 2e-8);
			y2 = y1;
			y1 = expected;
		}
	}
}

static unsigned SavedMode(AnotherFilterPlugin &device)
{
	std::map<std::string, Property *> settings;
	device.DuplicateProperties(settings);
	assert(settings.count("MODE"));
	const unsigned mode = static_cast<NumericProperty *>(settings["MODE"])->Value.AsUnsigned;
	for (std::map<std::string, Property *>::iterator i = settings.begin(); i != settings.end(); ++i)
		delete i->second;
	return mode;
}

static void CheckModeBlock(Rig &rig, Rig &reference, unsigned voice, unsigned block)
{
	for (unsigned n = 0; n < frames; ++n)
	{
		const float actual = rig.Output(n, voice);
		const float expected = reference.Output(n, voice);
		assert(std::memcmp(&actual, &expected, sizeof(actual)) == 0);
		if (block == 0)
			assert(expected == 0.0f);
	}
	if (block == 2)
		assert(reference.Output(0, voice) != 0.0f);
}

static void TestModeAndTail(unsigned initialMode, bool viaCommand)
{
	Rig rig(48000, frames);
	rig.SetKnob("Resonance", 1.0f);
	SelectorCommands commands(rig.device);
	commands.Register("Mode");
	const char *channels[] = {"Cutoff", "Mode"};
	rig.device.GetChannelHandler()->RegisterCommand("cutoff_mode", 'm', std::vector<std::string>(channels, channels + 2));
	Spiral::Panels::DeviceSource panel(&rig.device);
	panel.Collect();

	const char *classic[] = {"0", "-0.000e+99", "0x0p+40"};
	const char *tpt[] = {"1", "1000000000000000000e-18", "0x8.0000000000000000p-3"};
	for (unsigned epoch = 0; epoch < 3; ++epoch)
	{
		const unsigned mode = epoch == 1 ? 1 - initialMode : initialMode;
		Rig reference(48000, frames);
		reference.SetMode(mode);
		rig.SetKnob("Cutoff", 0.1f);
		reference.SetKnob("Cutoff", 0.1f);
		reference.SetKnob("Resonance", 1.0f);

		for (unsigned block = 0; block < 4; ++block)
		{
			if (block == 0)
			{
				const char *token = mode ? tpt[epoch] : classic[epoch];
				if (viaCommand)
					commands.Select("Mode", token);
				else
					assert(panel.WriteText("MODE", token));
			}
			if (block == 2)
			{
				if (viaCommand)
				{
					// The valid cutoff must reach the ringing filter even with a bad mode in the same command.
					const char *args[] = {"0.125", "1oops"};
					assert(panel.Command("cutoff_mode", std::vector<std::string>(args, args + 2)));
				}
				else
					rig.SetKnob("Cutoff", 0.125f);
				rig.SetKnob("Cutoff", std::numeric_limits<float>::infinity());
				reference.SetKnob("Cutoff", 0.125f);
			}
			if (block == 3)
			{
				rig.SetMode(1 - mode);
				rig.SetMode(mode);
			}
			rig.SetMode(std::numeric_limits<unsigned>::max());
			commands.Reject("Mode", "MODE");
			rig.device.GetChannelHandler()->FlushChannels();

			Silence(rig);
			Silence(reference);
			if (block == 1)
			{
				rig.SetInput(frames - 1, 0.5f, 0, 0);
				reference.SetInput(frames - 1, 0.5f, 0, 0);
			}
			rig.Render();
			reference.Render();
			CheckModeBlock(rig, reference, 0, block);
			assert(SavedMode(rig.device) == mode);
		}
	}
}

static void TestPendingKnob(unsigned mode, const char *name)
{
	Rig rig(48000, frames), reference(48000, frames);
	rig.SetMode(mode);
	reference.SetMode(mode);

	const float valid[] = {0.0f, -0.0f, std::numeric_limits<float>::denorm_min(),
	                       std::numeric_limits<float>::min(), 1e-20f, 0.00001f, 0.25f, 1.0f};
	const float invalid[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
	                         -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::max(),
	                         -std::numeric_limits<float>::max(), 1e20f, -1e20f,
	                         -std::numeric_limits<float>::denorm_min(), nextafterf(1.0f, 2.0f)};

	for (unsigned v = 0; v < sizeof(valid) / sizeof(valid[0]); ++v)
	{
		for (unsigned f = 0; f < sizeof(invalid) / sizeof(invalid[0]); ++f)
		{
			rig.SetKnob("Cutoff", 0.125f);
			reference.SetKnob("Cutoff", 0.125f);
			rig.SetKnob("Resonance", 0.875f);
			reference.SetKnob("Resonance", 0.875f);
			Silence(rig);
			Silence(reference);
			rig.SetInput(frames - 1, 0.5f, 0, 0);
			reference.SetInput(frames - 1, 0.5f, 0, 0);
			rig.Render();
			reference.Render();

			rig.SetKnob(name, valid[v]);
			rig.SetKnob(name, invalid[f]);
			reference.SetKnob(name, valid[v]);

			for (unsigned block = 0; block < 4; ++block)
			{
				Silence(rig);
				Silence(reference);
				if (block == 1)
					rig.SetKnob(name, invalid[f]);
				if (block == 2)
				{
					rig.SetInput(0, -0.25f, 0, 0);
					reference.SetInput(0, -0.25f, 0, 0);
				}

				rig.Render();
				reference.Render();
				rig.AssertKnob(name, valid[v]);
				for (unsigned voice = 0; voice < voiceCount; ++voice)
				{
					if (block == 0)
						assert(reference.Output(0, voice) != 0.0f);

					for (unsigned n = 0; n < frames; ++n)
					{
						const float actual = rig.Output(n, voice);
						const float expected = reference.Output(n, voice);
						assert(std::isfinite(expected));
						assert(std::memcmp(&actual, &expected, sizeof(actual)) == 0);
					}
				}
			}
		}
	}
}

static void RenderKnobBlock(Rig &rig, Rig &reference, bool impulse)
{
	Silence(rig);
	Silence(reference);
	if (impulse)
	{
		rig.SetInput(frames - 1, 0.5f, 0, 0);
		reference.SetInput(frames - 1, 0.5f, 0, 0);
	}

	rig.Render();
	reference.Render();
	for (unsigned voice = 0; voice < voiceCount; ++voice)
		for (unsigned n = 0; n < frames; ++n)
		{
			const float actual = rig.Output(n, voice);
			const float expected = reference.Output(n, voice);
			assert(std::isfinite(expected));
			assert(std::memcmp(&actual, &expected, sizeof(actual)) == 0);
		}
}

static void TestPanelKnobs(unsigned mode)
{
	Rig rig(48000, frames), reference(48000, frames);
	rig.SetMode(mode);
	reference.SetMode(mode);
	std::vector<std::string> names;
	names.push_back("Cutoff");
	names.push_back("Resonance");
	rig.device.GetChannelHandler()->RegisterCommand("Knobs", 'k', names);
	Spiral::Panels::DeviceSource panel(&rig.device);
	panel.Collect();
	const char *bad[] = {"junk", "", "0.5tail", "snan", "-snan", "nan(0x12345)", "nan", "inf", "-inf", "1e300", "-1e300", "-1e-100",
	                     "1e-9999", "1.00000001", "1.00000000000000000001", "0x1.000000000000000001p0"};
	const char *good[] = {"0", "-0", "0x1p-149", " 0.25 ", "0.99999999999999999999", "1"};
	const float expected[] = {0, -0.0f, std::numeric_limits<float>::denorm_min(), 0.25f, 1, 1};

	for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		for (unsigned k = 0; k < names.size(); ++k)
		{
			const unsigned v = i % (sizeof(expected) / sizeof(expected[0]));
			rig.SetKnob("Cutoff", 0.125f);
			reference.SetKnob("Cutoff", 0.125f);
			rig.SetKnob("Resonance", 0.875f);
			reference.SetKnob("Resonance", 0.875f);
			RenderKnobBlock(rig, reference, true);

			// One valid sibling in either slot must survive the bad argument.
			std::vector<std::string> args(2, bad[i]);
			args[k] = good[v];
			assert(panel.Command("Knobs", args));
			reference.SetKnob(names[k].c_str(), expected[v]);
			args[k] = bad[i];
			assert(!panel.WriteText(k ? "RESONANCE" : "CUTOFF", bad[i]));
			assert(!panel.Command("Knobs", args));
			RenderKnobBlock(rig, reference, false);
			assert(reference.Output(0) != 0.0f);
			rig.AssertKnob(names[k].c_str(), expected[v]);
			rig.AssertKnob(names[1 - k].c_str(), k ? 0.125f : 0.875f);

			assert(!panel.Command("Knobs", args));
			RenderKnobBlock(rig, reference, false);
			RenderKnobBlock(rig, reference, true);
		}
}

// Exercise the widget callbacks and their command handlers without a window.
class CommandPanelHost : public Spiral::Panels::PanelHost
{
public:
	void Origin(int &x, int &y) const { x = y = 0; }
	int Width() const { return 100; }
	int Height() const { return 100; }
	void Resize(int, int) {}
	void Redraw() {}
	void BeginBuild() {}
	void EndBuild() {}
	void ClearViews() {}
};

template<class Control>
class CommandControl : public Control
{
public:
	CommandControl(Spiral::Panels::Panel &panel, const Spumoni::JSON &node) : Control(panel, node)
	{
		this->ReadHandlers();
		assert(this->Handles("value_changed"));
	}
	using Control::Fire;
};

template<class Control>
static void CheckSignalingKnob(unsigned mode, unsigned slot)
{
	using namespace Spiral::Panels;
	Rig rig(48000, frames), reference(48000, frames);
	rig.SetMode(mode);
	reference.SetMode(mode);
	Spiral::Core::ChannelHandler &channels = *rig.device.GetChannelHandler();
	const char *const names[] = {"Cutoff", "Resonance"};
	const char *name = names[slot];
	channels.RegisterCommand("Knobs", 'k', std::vector<std::string>(names, names + 2));
	channels.RegisterCommand(name, 'k', std::vector<std::string>(1, name));
	CommandPanelHost host;
	DeviceSource *source = new DeviceSource(&rig.device);
	Panel panel(host, source);
	Spumoni::JSONOwner document(Spumoni::ParseJSONText(
	    "{\"panel\":{},\"properties\":[{\"property\":\"COMMAND\",\"type\":\"string\"}]}"));
	assert(document.get() && panel.Build(*document));
	Spumoni::JSONOwner node(Spumoni::ParseJSONText(std::string("{\"on\":{\"value_changed\":[") +
	    "{\"write\":\"COMMAND\",\"value\":\"" + name + "\",\"with\":[\"value\"]}]}}"));
	assert(node.get());
	CommandControl<Control> control(panel, *node);
	const double signaling = std::numeric_limits<double>::signaling_NaN();
	const double bad[] = {signaling, -signaling};
	const float good[] = {0.0f, std::numeric_limits<float>::denorm_min(), 0.25f};

	for (unsigned i = 0; i < 2; ++i)
		for (unsigned v = 0; v < sizeof(good) / sizeof(good[0]); ++v)
		{
			rig.SetKnob("Cutoff", 0.125f);
			reference.SetKnob("Cutoff", 0.125f);
			rig.SetKnob("Resonance", 0.875f);
			reference.SetKnob("Resonance", 0.875f);
			RenderKnobBlock(rig, reference, true);

			control.Changed(good[v]);
			assert(channels.CommandsQueued());
			reference.SetKnob(name, good[v]);
			feclearexcept(FE_ALL_EXCEPT);
			assert(!source->Write(slot ? "RESONANCE" : "CUTOFF", bad[i]));
			assert(!panel.Command(name, std::vector<std::string>(1, i ? "-snan" : "snan")));
			control.Changed(bad[i]);
			assert(!fetestexcept(FE_ALL_EXCEPT));
			// Numeric event arguments can also reach the command formatter directly.
			control.Fire("value_changed", bad[i]);
			assert(!fetestexcept(FE_ALL_EXCEPT));
			RenderKnobBlock(rig, reference, false);
			assert(!channels.CommandsQueued() && reference.Output(0) != 0.0f);
			rig.AssertKnob(name, good[v]);

			// A binary command can carry an actual signaling float to the audio thread.
			rig.SetKnob(name, 0.5f);
			reference.SetKnob(name, 0.5f);
			float payload[] = {0.25f, 0.25f};
			const float signal = std::numeric_limits<float>::signaling_NaN();
			payload[slot] = i ? -signal : signal;
			reference.SetKnob(names[1 - slot], 0.25f);
			feclearexcept(FE_ALL_EXCEPT);
			assert(channels.SendCommand(CommandRingBuffer::Command("Knobs", "ff",
			    reinterpret_cast<const char *>(payload), sizeof(payload))));
			rig.device.UpdateChannelHandler();
			assert(!fetestexcept(FE_ALL_EXCEPT));
			RenderKnobBlock(rig, reference, false);
			rig.AssertKnob(name, 0.5f);
			rig.AssertKnob(names[1 - slot], 0.25f);
			RenderKnobBlock(rig, reference, true);
		}
}

static void TestCables(unsigned mode)
{
	Rig rig(44100, frames), reference(44100, frames);
	rig.SetMode(mode);
	reference.SetMode(mode);
	rig.SetKnob("Cutoff", 0.3f);
	reference.SetKnob("Cutoff", 0.3f);
	rig.SetKnob("Resonance", 0.9f);
	reference.SetKnob("Resonance", 0.9f);

	const float faults[] = {
		std::numeric_limits<float>::quiet_NaN(),
		std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
		4096.0f, -4096.0f, 1e6f, -1e6f,
		std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()
	};

	for (unsigned f = 0; f < sizeof(faults) / sizeof(faults[0]); ++f)
	{
		for (unsigned block = 0; block < 6; ++block)
		{
			for (unsigned n = 0; n < frames; ++n)
			{
				const float audio = block == 0 && n == frames - 1 ? 0.5f : 0.0f;
				rig.SetInput(n, audio, 0.1f, -0.05f);
				reference.SetInput(n, audio, 0.1f, -0.05f);

				if (block == 1 || block == 2)
				{
					const unsigned port = (n + block) % 3;
					rig.SetFirstVoiceCable(port, n, faults[f]);
					reference.SetFirstVoiceCable(port, n, 0.0f);
				}
			}

			rig.Render();
			reference.Render();
			for (unsigned voice = 0; voice < voiceCount; ++voice)
			{
				for (unsigned n = 0; n < frames; ++n)
				{
					const float actual = rig.Output(n, voice);
					const float expected = reference.Output(n, voice);
					assert(std::isfinite(expected));
					assert(std::memcmp(&actual, &expected, sizeof(actual)) == 0);
					if (block == 1 && n == 0)
						assert(expected != 0);
				}
			}
		}
	}
}

static void TestModulationAndNyquist()
{
	Rig modulated(48000, frames), knobs(48000, frames);
	modulated.SetMode(1);
	knobs.SetMode(1);
	modulated.SetKnob("Cutoff", 0.25f);
	modulated.SetKnob("Resonance", 0.5f);

	for (unsigned block = 0; block < 8; ++block)
	{
		const float cv = block % 2 ? 0.125f : -0.125f;
		knobs.SetKnob("Cutoff", 0.25f + cv);
		knobs.SetKnob("Resonance", 0.5f - cv);
		for (unsigned n = 0; n < frames; ++n)
		{
			const float x = n == 0 ? 0.125f : 0;
			modulated.SetInput(n, x, cv, -cv);
			knobs.SetInput(n, x, 0, 0);
		}
		modulated.Render();
		knobs.Render();
		for (unsigned n = 0; n < frames; ++n)
			assert(modulated.Output(n) == knobs.Output(n));
	}

	// At 8 kHz the cutoff control alone can exceed Nyquist. Exercise both
	// limits under modulation, then check the low-pass zero at Nyquist.
	Rig lowRate(8000, frames);
	lowRate.SetMode(1);
	lowRate.SetKnob("Cutoff", 1);
	lowRate.SetKnob("Resonance", 1);
	for (unsigned block = 0; block < 128; ++block)
	{
		for (unsigned n = 0; n < frames; ++n)
		{
			const float cv = block < 4 && (n / 10) % 2 ? -2.f : 2.f;
			lowRate.SetInput(n, n % 2 ? -0.5f : 0.5f, cv, 0);
		}
		lowRate.Render();
		for (unsigned n = 0; n < frames; ++n)
		{
			assert(std::fabs(lowRate.Output(n)) <= 1);
			if (block == 127)
				assert(std::fabs(lowRate.Output(n)) < 1e-6);
		}
	}
}

static void TestPatchCompatibility()
{
	Rig source(48000, frames), oldPatch(48000, frames), copy(48000, frames);
	assert(SavedMode(source.device) == 0);
	source.SetKnob("Cutoff", 0.25f);
	source.SetMode(1);
	Silence(source);
	source.Render();
	assert(copy.device.CopyDevice(&source.device));
	assert(SavedMode(copy.device) == 1);

	std::map<std::string, Property *> settings;
	source.device.DuplicateProperties(settings);
	delete settings["MODE"];
	settings.erase("MODE");
	assert(oldPatch.device.LoadProperties(settings));
	assert(SavedMode(oldPatch.device) == 0);
	for (std::map<std::string, Property *>::iterator i = settings.begin(); i != settings.end(); ++i)
		delete i->second;
}

int main()
{
	const unsigned rates[] = {44100, 48000, 96000};
	const float cutoffs[] = {0, 0.01f, 0.1f, 0.8f, 1};
	for (unsigned r = 0; r < sizeof(rates) / sizeof(rates[0]); ++r)
		for (unsigned c = 0; c < sizeof(cutoffs) / sizeof(cutoffs[0]); ++c)
			for (unsigned q = 0; q <= 2; ++q)
				TestImpulse(rates[r], cutoffs[c], q * 0.5f);
	for (unsigned mode = 0; mode < 2; ++mode)
	{
		TestModeAndTail(mode, false);
		TestModeAndTail(mode, true);
		TestPanelKnobs(mode);
		CheckSignalingKnob<Spiral::Panels::SliderControl>(mode, 0);
		CheckSignalingKnob<Spiral::Panels::KnobControl>(mode, 1);
		TestPendingKnob(mode, "Cutoff");
		TestPendingKnob(mode, "Resonance");
	}
	TestCables(0);
	TestCables(1);
	TestModulationAndNyquist();
	TestPatchCompatibility();
	std::puts("AnotherFilter impulse, controls, switching, tails and patch compatibility passed.");
	return 0;
}
