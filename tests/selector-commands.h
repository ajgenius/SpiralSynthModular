// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FILTER_TEST_SELECTOR_COMMANDS_H
#define FILTER_TEST_SELECTOR_COMMANDS_H

#include "DeviceSource.h"
#include "SpiralPlugin.h"
#include <cassert>
#include <string>
#include <vector>

// Exercise the text-to-command path that feeds the same channel as a panel edit.
class SelectorCommands
{
public:
	explicit SelectorCommands(SpiralPlugin &plugin) : panel(&plugin), channels(*plugin.GetChannelHandler())
	{
		panel.Collect();
	}

	void Register(const char *label)
	{
		channels.RegisterCommand(label, 't', std::vector<std::string>(1, label));
	}

	void Reject(const char *label, const char *key)
	{
		const char *bad[] = {"", "1oops", "0.5", "-1", "nan", "inf", "4294967296", "1e-9999",
		                     "0.99999999999999999999", "1.00000000000000000001", "0x1.000000000000000001p0"};
		assert(panel.FindField(key) >= 0);
		for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		{
			assert(!panel.WriteText(key, bad[i]));
			assert(!panel.Command(label, std::vector<std::string>(1, bad[i])));
		}
	}

	void Select(const char *label, const char *text)
	{
		assert(panel.Command(label, std::vector<std::string>(1, text)));
	}

private:
	Spiral::Panels::DeviceSource panel;
	Spiral::Core::ChannelHandler &channels;
};

#endif
