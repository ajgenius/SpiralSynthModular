// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef FILTER_TEST_KNOB_COMMAND_PANEL_H
#define FILTER_TEST_KNOB_COMMAND_PANEL_H

#include "Controls.h"
#include "JSON.h"
#include "../libs/libSpiralPanels/include/Panel.h"
#include <cassert>

namespace KnobCommandTest
{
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

	inline void BuildCommandPanel(Spiral::Panels::Panel &panel)
	{
		Spumoni::JSONOwner document(Spumoni::ParseJSONText(
		    "{\"panel\":{},\"properties\":[{\"property\":\"COMMAND\",\"type\":\"string\"}]}"));
		assert(document.get() && panel.Build(*document));
	}

	inline Spumoni::JSON *CommandNode(const std::string &name)
	{
		Spumoni::JSON *node = Spumoni::ParseJSONText(std::string("{\"on\":{\"value_changed\":[") +
		    "{\"write\":\"COMMAND\",\"value\":\"" + name + "\",\"with\":[\"value\"]}]}}");
		assert(node);
		return node;
	}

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
}

#endif
