// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_FunctionPlot("FunctionPlot", &FunctionPlotControl::Create);

		PanelControl *FunctionPlotControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new FunctionPlotControl(panel, node));
		}

		FunctionPlotControl::FunctionPlotControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Plot(NULL)
		{
			const Spumoni::JSON *samples = node.Get("samples");
			const Spumoni::JSON *key = samples ? samples->Get("property") : NULL;

			if (key && key->GetType() == Spumoni::JSON::String && samples->Keys().size() == 1)
				m_Channel = key->Text();

			if (m_Channel.empty() || !panel.Source() || !panel.Source()->ReadFloats(m_Channel, m_Values))
			{
				panel.Report(Name() + ".samples: expected a float table property: " + m_Channel);
				return;
			}

			m_Plot = MakeView<PlotView>("FunctionPlot", *this, node);
			if (m_Plot)
			{
				Adopt(m_Plot);
				m_Plot->SetValues(m_Values);
			}
		}

		void FunctionPlotControl::Load()
		{
			std::vector<float> values;

			if (m_Plot && m_Panel.Source() && m_Panel.Source()->ReadFloats(m_Channel, values) && values != m_Values)
			{
				m_Values = values;
				m_Plot->SetValues(m_Values);
			}
		}

		void FunctionPlotControl::Refresh()
		{
			Load();
		}
	}
}
