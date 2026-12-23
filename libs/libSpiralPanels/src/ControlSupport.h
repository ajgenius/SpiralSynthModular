// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_CONTROL_SUPPORT_H
#define SPIRAL_PANELS_CONTROL_SUPPORT_H

#include "Controls.h"
#include "JSON.h"
#include "Panel.h"
#include "PanelControlRegistry.h"
#include "PanelProperty.h"
#include "PanelSource.h"
#include <climits>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace Spiral
{
	namespace Panels
	{
		template <class View>
		static View *MakeView(const char *type, PanelControl &control, const Spumoni::JSON &node)
		{
			return dynamic_cast<View *>(ViewRegistry::Get().Create(type, control, node));
		}

		template <class Made>
		static PanelControl *Viewed(Made *made)
		{
			if (made->View())
				return made;

			delete made;

			return NULL;
		}

		static inline Feed *RequestFeed(Panel &panel, const Spumoni::JSON &node, bool ordered)
		{
			const Spumoni::JSON *samples = node.Get("samples");
			const Spumoni::JSON *port = samples ? samples->Get("port") : NULL;

			if (!port || port->GetType() != Spumoni::JSON::String || samples->Keys().size() != 1 || !panel.Source())
				return NULL;

			const std::string &name = port->Text();
			const bool output = name.compare(0, 4, "out:") == 0;
			const size_t first = output ? 4 : 3;

			if ((!output && name.compare(0, 3, "in:") != 0) || name.size() <= first ||
			    (name[first] == '0' && name.size() != first + 1))
				return NULL;

			int index = 0;
			for (size_t i = first; i < name.size(); ++i)
			{
				const int digit = name[i] - '0';
				if (digit < 0 || digit > 9 || index > (INT_MAX - digit) / 10)
					return NULL;

				index = index * 10 + digit;
			}

			return panel.Source()->RequestFeed(output, index, ordered);
		}

		static inline int IntAt(const std::vector<unsigned char> &bytes, size_t index)
		{
			int value = 0;

			if ((index + 1) * sizeof(int) <= bytes.size())
				std::memcpy(&value, &bytes[index * sizeof(int)], sizeof(value));

			return value;
		}
	}
}

#endif
