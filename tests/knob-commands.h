// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FILTER_TEST_KNOB_COMMANDS_H
#define FILTER_TEST_KNOB_COMMANDS_H

#include "DeviceSource.h"
#include "knob-command-panel.h"
#include <fenv.h>
#include "SpiralPlugin.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace KnobCommandTest
{
	inline std::string Number(double value)
	{
		char text[64];
		std::snprintf(text, sizeof(text), "%.17g", value);
		return text;
	}

	template<class Plugin, size_t N>
	void Check(const char *const (&labels)[N], const char *selector, int selection, unsigned outputs)
	{
		const unsigned frames = 32;
		HostInfo host = HostInfo();
		host.SAMPLERATE = 48000;
		host.BUFSIZE = frames;
		Plugin filter, reference;
		filter.Initialise(&host);
		reference.Initialise(&host);
		Sample audio(frames);
		assert(filter.SetInput(0, &audio) && reference.SetInput(0, &audio));

		Spiral::Core::ChannelHandler &channels = *filter.GetChannelHandler();
		channels.RegisterCommand("Knobs", 'k', std::vector<std::string>(labels, labels + N));
		CommandPanelHost hostPanel;
		Spiral::Panels::Panel panel(hostPanel, new Spiral::Panels::DeviceSource(&filter));
		BuildCommandPanel(panel);
		channels.Set(selector, selection);
		reference.GetChannelHandler()->Set(selector, selection);

		float low[N], high[N], warm[N];
		for (size_t k = 0; k < N; ++k)
		{
			assert(channels.FloatBounds(labels[k], low[k], high[k]));
			warm[k] = low[k] + (high[k] - low[k]) * 0.25f;
		}

		for (size_t k = 0; k < N; ++k)
		{
			channels.RegisterCommand(labels[k], 'k', std::vector<std::string>(1, labels[k]));
			Spumoni::JSONOwner node(CommandNode(labels[k]));
			CommandControl<Spiral::Panels::SliderControl> slider(panel, *node);
			CommandControl<Spiral::Panels::KnobControl> knob(panel, *node);

			const float good[] = {low[k], nextafterf(low[k], high[k]), high[k], warm[k],
			                      low[k] <= 0 ? 0.0f : high[k], low[k] <= 0 ? 1e-20f : low[k]};
			const std::string bad[] = {"snan", "-snan", "junk", "0.5tail", "nan", "inf", "-inf", "1e300", "-1e300", "1e-9999",
			                           Number(nextafter(double(low[k]), -1e100)), Number(nextafter(double(high[k]), 1e100))};

			for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
			{
				const float edit = good[i % (sizeof(good) / sizeof(good[0]))];
				for (size_t j = 0; j < N; ++j)
				{
					channels.Set(labels[j], warm[j]);
					reference.GetChannelHandler()->Set(labels[j], warm[j]);
				}
				audio.Set(0.0f);
				audio.Set(frames - 1, 0.125f);
				filter.UpdateChannelHandler();
				reference.UpdateChannelHandler();
				filter.Execute();
				reference.Execute();

				// Preserve each position in a mixed packet, then reject a bad-only packet.
				std::vector<std::string> args(N, "junk");
				args[k] = Number(edit);
				assert(panel.Command("Knobs", args));
				reference.GetChannelHandler()->Set(labels[k], edit);
				const bool signaling = bad[i] == "snan" || bad[i] == "-snan";
				const bool negative = bad[i] == "-snan";
				if (signaling)
				{
					const double signal = std::numeric_limits<double>::signaling_NaN();
					const double value = negative ? -signal : signal;
					feclearexcept(FE_ALL_EXCEPT);
					slider.Changed(value);
					knob.Changed(value);
					knob.Fire("value_changed", value);
					assert(!fetestexcept(FE_ALL_EXCEPT));
				}

				float expectedEdit = edit;
				args[k] = bad[i];
				for (unsigned block = 0; block < 3; ++block)
				{
					assert(!panel.Command("Knobs", args));
					// Classic Moog and SVFilter clear their history on an exactly silent sample.
					audio.Set(signaling && block < 2 ? std::ldexp(1.0f, -36) : 0.0f);
					// A binary float can still be signaling when the audio thread reads it.
					if (signaling && block == 1)
					{
						expectedEdit = warm[k];
						channels.Set(labels[k], expectedEdit);
						reference.GetChannelHandler()->Set(labels[k], expectedEdit);
						const float signal = std::numeric_limits<float>::signaling_NaN();
						const float payload = negative ? -signal : signal;
						feclearexcept(FE_ALL_EXCEPT);
						assert(channels.SendCommand(CommandRingBuffer::Command(labels[k], "f",
						    reinterpret_cast<const char *>(&payload), sizeof(payload))));
					}
					if (block == 2)
						audio.Set(0, -0.25f);
					filter.UpdateChannelHandler();
					assert(!channels.CommandsQueued());
					if (signaling && block == 1)
						assert(!fetestexcept(FE_ALL_EXCEPT));
					reference.UpdateChannelHandler();
					filter.Execute();
					reference.Execute();

					for (size_t j = 0; j < N; ++j)
					{
						float readback;
						const float expected = j == k ? expectedEdit : warm[j];
						assert(channels.Peek(labels[j], 0, &readback, sizeof(readback)));
						assert(std::memcmp(&readback, &expected, sizeof(expected)) == 0);
					}
					for (unsigned port = 0; port < outputs; ++port)
					{
						Sample *actual, *wanted;
						assert(filter.GetOutput(port, &actual) && reference.GetOutput(port, &wanted));
						for (unsigned n = 0; n < frames; ++n)
						{
							assert(std::isfinite((*wanted)[n]));
							assert(std::memcmp(&(*actual)[n], &(*wanted)[n], sizeof(float)) == 0);
						}
					}
				}
			}
		}
	}
}

#endif
