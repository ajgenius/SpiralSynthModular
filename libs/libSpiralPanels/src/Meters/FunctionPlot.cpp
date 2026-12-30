// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"

namespace Spiral
{
	namespace Panels
	{
		namespace
		{
			class Readings: public Data::Formula::Names
			{
			public:
				Readings(const Data::Formula &formula, const Names &panel)
				{
					const std::set<std::string> fields = formula.Fields();

					for (std::set<std::string>::const_iterator f = fields.begin(); f != fields.end(); ++f)
						if (panel.HasField(*f))
							Values[*f] = panel.Field(*f);

					Values["t"] = 0;
				}

				bool HasField(const std::string &name) const
				{
					return Values.count(name) != 0;
				}

				double Field(const std::string &name) const
				{
					return Values.find(name)->second;
				}

				std::map<std::string, double> Values;
			};
		}

		static PanelControlRegistry::Entry s_FunctionPlot("FunctionPlot", &FunctionPlotControl::Create);

		PanelControl *FunctionPlotControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new FunctionPlotControl(panel, node));
		}

		FunctionPlotControl::FunctionPlotControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Plot(NULL)
		{
			if (!ReadSamples(node.Get("samples")))
				return;

			m_Plot = MakeView<PlotView>("FunctionPlot", *this, node);
			if (m_Plot)
			{
				Adopt(m_Plot);
				m_Plot->SetValues(m_Values);

				const double divisions = NumberOf(node.Get("divisions"), 10);

				if (divisions >= 2 && divisions <= 100 && divisions == (int)divisions)
					m_Plot->SetDivisions((int)divisions);
				else
					panel.Report(Name() + ".divisions: expected a whole number from 2 to 100");
			}
		}

		bool FunctionPlotControl::ReadSamples(const Spumoni::JSON *samples)
		{
			const bool alone = samples && samples->Keys().size() == 1;
			const Spumoni::JSON *key = alone ? samples->Get("property") : NULL;
			const Spumoni::JSON *formula = alone ? samples->Get("formula") : NULL;

			if (formula && formula->GetType() == Spumoni::JSON::String)
			{
				const Panel::Scope scope(m_Panel, m_RowSource);
				std::string problem;

				if (!Data::Formula::Parse(formula->Text(), m_Formula, problem) ||
				    !m_Formula.Verify(Readings(m_Formula, scope), problem))
				{
					m_Panel.Report(Name() + ".samples: " + problem);
					return false;
				}

				Compute();
				return true;
			}

			if (key && key->GetType() == Spumoni::JSON::String)
				m_Channel = key->Text();

			if (m_Channel.empty() || !m_Panel.Source() || !m_Panel.Source()->ReadFloats(m_Channel, m_Values))
			{
				m_Panel.Report(Name() + ".samples: expected a float table property: " + m_Channel);
				return false;
			}

			return true;
		}

		void FunctionPlotControl::Compute()
		{
			Readings now(m_Formula, Panel::Scope(m_Panel, m_RowSource));

			if (now.Values == m_Read)
				return;

			m_Read = now.Values;
			m_Values.resize(W());
			double &time = now.Values["t"];

			for (size_t i = 0; i < m_Values.size(); ++i)
			{
				time = (double)i / m_Values.size();
				m_Values[i] = m_Formula.Evaluate(now);
			}

			if (m_Plot)
				m_Plot->SetValues(m_Values);
		}

		void FunctionPlotControl::Load()
		{
			std::vector<float> values;

			if (m_Plot && m_Channel.empty())
				Compute();
			else if (m_Plot && m_Panel.Source() && m_Panel.Source()->ReadFloats(m_Channel, values) && values != m_Values)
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
