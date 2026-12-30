// SPDX-License-Identifier: GPL-2.0-or-later
#include "Patch.h"
#include "ControlSupport.h"
#include <algorithm>
#include <cstdio>

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_StepLevels("StepLevels", &StepLevelsControl::Create);

		static const int MostWaits = 200;

		static std::string NameOf(const std::string &pattern, int step)
		{
			static const std::string mark = "{step}";
			const size_t at = pattern.find(mark);

			if (at == std::string::npos)
				return pattern;

			char number[16];
			std::snprintf(number, sizeof(number), "%d", step);

			return pattern.substr(0, at) + number + pattern.substr(at + mark.size());
		}

		PanelControl *StepLevelsControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new StepLevelsControl(panel, node));
		}

		StepLevelsControl::StepLevelsControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_View(NULL),
			m_Length(panel.FindProperty(TextOf(node.Get("length")))),
			m_First((int)NumberOf(node.Get("first"), 0))
		{
			m_Grid.TotalColumns = std::max(1, (int)NumberOf(node.Get("columns"), 16));
			m_Grid.TotalRows = m_Grid.Rows = std::max(1, (int)NumberOf(node.Get("rows"), 16));
			m_Grid.Span = m_Grid.TotalColumns;
			m_Grid.Gutter = NumberOf(node.Get("gutter"), 20);
			m_Grid.Header = NumberOf(node.Get("header"), 11);
			m_Grid.Width = m_W;
			m_Grid.Height = m_H;
			m_Grid.Levels.resize(m_Grid.TotalColumns);

			for (int column = 0; column < m_Grid.TotalColumns; ++column)
			{
				Step step;
				step.Value = panel.FindProperty(NameOf(TextOf(node.Get("value")), m_First + column));
				step.Live = panel.FindProperty(NameOf(TextOf(node.Get("live")), m_First + column));
				step.Low = panel.FindProperty(NameOf(TextOf(node.Get("low")), m_First + column));
				step.High = panel.FindProperty(NameOf(TextOf(node.Get("high")), m_First + column));
				step.Locked = panel.FindProperty(NameOf(TextOf(node.Get("locked")), m_First + column));
				m_Steps.push_back(step);
			}

			m_View = MakeView<RollView>("StepLevels", *this, node);

			if (m_View)
				Adopt(m_View);
		}

		LevelGrid &StepLevelsControl::Grid()
		{
			if (m_View)
				m_View->Size(m_Grid.Width, m_Grid.Height);

			return m_Grid;
		}

		void StepLevelsControl::Load()
		{
			Refresh();
		}

		void StepLevelsControl::Refresh()
		{
			const double length = m_Length ? m_Panel.Read(*m_Length) : -1;
			bool changed = length != m_Grid.End;
			m_Grid.End = length;

			for (size_t i = 0; i < m_Steps.size(); ++i)
			{
				Step &step = m_Steps[i];
				GridLevel &shown = m_Grid.Levels[i];
				GridLevel now = shown;

				if (step.Low)
					now.Low = m_Panel.Read(*step.Low);

				if (step.High)
					now.High = m_Panel.Read(*step.High);

				if (step.Locked)
					now.Locked = m_Panel.Read(*step.Locked) != 0;

				const PanelProperty *value = now.Locked && step.Live ? step.Live : step.Value;

				if (value)
				{
					const double held = m_Panel.Read(*value);

					if (now.Locked || (float)held == (float)now.Value)
						step.Waiting = 0;
					else if (step.Waiting > 0)
						--step.Waiting;

					if (step.Waiting == 0)
						now.Value = held;
				}

				changed |= now.Value != shown.Value || now.Low != shown.Low || now.High != shown.High
						|| now.Locked != shown.Locked;
				shown = now;
			}

			if (changed)
				m_View->Redraw();
		}

		void StepLevelsControl::Press(double x, double y)
		{
			Act(Grid().Begin(x, y));
		}

		void StepLevelsControl::Drag(double x, double y)
		{
			Act(Grid().DrawTo(x, y));
		}

		void StepLevelsControl::Release()
		{
			m_Grid.Finish();
		}

		void StepLevelsControl::Nudge(double x, int steps)
		{
			const int column = Grid().ColumnAt(x);

			if (!m_Grid.Open(column))
				return;

			const GridLevel &level = m_Grid.Levels[column];

			if (m_Grid.SetLevel(column, level.Value + steps * (level.High - level.Low) / 200))
				Act(std::vector<int>(1, column));
		}

		void StepLevelsControl::Clear(double x)
		{
			const int column = Grid().ColumnAt(x);

			if (m_Grid.Open(column) && m_Grid.SetLevel(column, m_Grid.Base(column)))
				Act(std::vector<int>(1, column));
		}

		void StepLevelsControl::Act(const std::vector<int> &columns)
		{
			for (size_t i = 0; i < columns.size(); ++i)
			{
				m_Steps[columns[i]].Waiting = MostWaits;

				Spiral::Data::Handlers::Arguments arguments;
				arguments["step"] = Spiral::Data::ControlValue((double)(m_First + columns[i]));
				arguments["value"] = Spiral::Data::ControlValue(m_Grid.Levels[columns[i]].Value);
				Fire("step_changed", arguments);
			}

			if (!columns.empty())
				m_View->Redraw();
		}

		void StepLevelsControl::DeclareEvents(std::vector<Event> &out) const
		{
			static const Event changed = {"step_changed", {"step", "value", NULL}};
			PanelControl::DeclareEvents(out);
			out.push_back(changed);
		}
	}
}
