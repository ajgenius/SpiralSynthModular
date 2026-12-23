// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry registration("TimingNotation", &TimingNotationControl::Create);

		PanelControl *TimingNotationControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new TimingNotationControl(panel, node));
		}

		TimingNotationControl::TimingNotationControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Display(MakeView<TimingNotationView>("TimingNotation", *this, node)),
			m_Tempo(120), m_Note(0), m_Beats(4), m_Unit(4)
		{
			NumberInput("tempo", m_Tempo);
			NumberInput("tempo_note", m_Note);
			NumberInput("beats", m_Beats);
			NumberInput("beat_unit", m_Unit);
			Adopt(m_Display);
		}

		void TimingNotationControl::Load()
		{
			if (m_Display)
				m_Display->SetTiming(m_Tempo, int(m_Note), int(m_Beats), int(m_Unit));
		}
	}
}
