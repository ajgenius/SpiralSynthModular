// SPDX-License-Identifier: GPL-2.0-or-later
/*  SpiralSynthModular
 *  Copyright (C) 2026 ajgenius
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
#ifndef SPIRAL_PANELS_PANEL_H
#define SPIRAL_PANELS_PANEL_H

#include "Binding.h"
#include "MemorySource.h"
#include "RowSource.h"
#include "Handlers.h"
#include "RangeConstraint.h"
#include "ValueRule.h"
#include "ControlView.h"
#include <map>
#include <string>
#include <vector>

namespace Spumoni
{
	class JSON;
}

namespace Spiral
{
	namespace Panels
	{
		class Document;
		class Node;
	}
}

namespace Spiral
{
	namespace Panels
	{
		class PanelSource;
		class PanelControl;
		class PanelProperty;

		class Panel: public Spiral::Data::DataObserver
		{
		public:
			Panel(PanelHost &host, PanelSource *source);
			virtual ~Panel();

			bool Build(const Spumoni::JSON &document, std::string *error = NULL);
			bool Build(const Spiral::Panels::Document &document, std::string *error = NULL);
			void BuildChildren(const Spumoni::JSON &children, int originX, int originY);
			void BuildNodes(const std::vector<Spiral::Panels::Node *> &nodes, int originX, int originY);

			void Load(bool patch = false);
			void Refresh();
			virtual void DataChanged(Spiral::Data::DataSource &source, int field);
			virtual void DataSourceDestroyed(Spiral::Data::DataSource &source);
			bool Loading() const { return m_Loading; }
			bool LoadingPatch() const { return m_Patch; }

			const PanelProperty *FindProperty(const std::string &name) const;
			const PanelProperty *FindOnRow(const std::string &source, const std::string &name) const;
			PanelControl *FindControl(const std::string &name) const;
			bool Write(const PanelProperty &property, double value);
			void WriteText(const PanelProperty &property, const std::string &text);
			bool Command(const std::string &name, const std::vector<std::string> &args = std::vector<std::string>());
			bool Constrain(PanelControl &control, const PanelProperty &property, double value);
			bool Select(const PanelProperty &property, double value, std::vector<PanelControl *> &released) const;
			double Read(const PanelProperty &property) const;
			std::string ReadText(const PanelProperty &property) const;
			PanelSource *Source() const { return m_Source; }
			Spiral::Data::RowSource *Rows(const std::string &source) const;
			unsigned PointColumns(const Spiral::Data::RowSource &rows, const Spumoni::JSON &binding,
				const char *const *names, int *fields, unsigned width, bool resize) const;
			long FirstRow(const std::string &source) const;
			long RowNumber(const std::string &source) const;
			bool IsState(const PanelProperty &property) const;
			void SaveState(std::map<std::string, Spiral::Data::ControlValue> &state) const;
			void LoadState(const std::map<std::string, Spiral::Data::ControlValue> &state);

			const std::string &Title() const { return m_Title; }
			const std::string &Icon() const { return m_Icon; }
			const std::string &Help() const { return m_Help; }
			long PluginId() const { return m_PluginId; }

			size_t LayoutCount() const { return m_Layouts.size(); }
			const std::string &LayoutName(size_t index) const
			{
				return m_Layouts[index].Name;
			}

			size_t Layout() const { return m_Layout; }
			void ApplyLayout(size_t index);
			size_t ModeCount() const { return m_Modes.size(); }
			const std::string &ModeName(size_t index) const
			{
				return m_Modes[index].Name;
			}

			size_t Mode() const { return m_Mode; }
			void SelectMode(size_t index);
			bool InputOffered(int port, bool offered) const;
			bool OfferInput(int port, bool offered);
			void StartInputs(std::map<int, bool> &device);
			const std::vector<std::string> &Unsupported() const { return m_Unsupported; }
			void Report(const std::string &problem)
			{
				m_Unsupported.push_back(problem);
			}

			bool Building() const { return m_Building; }

			class Scope: public Spiral::Data::ValueRule::Scope
			{
			public:
				explicit Scope(const Panel &panel, const std::string &rows = std::string())
					: m_Panel(panel), m_Rows(rows)
				{
				}

				bool HasField(const std::string &name) const;
				double Field(const std::string &name) const;
				bool HasAttribute(const std::string &control, const std::string &attribute) const;
				double Attribute(const std::string &control, const std::string &attribute) const;
				std::string Localize(const Spiral::Data::ValueRule::Text &text) const
				{
					return text.fallback;
				}

			private:
				const Panel &m_Panel;
				const std::string m_Rows;
			};

			class HandlerScope: public Spiral::Data::Handlers::Scope
			{
			public:
				HandlerScope(const Panel &panel, const PanelControl &control): m_Panel(panel), m_Control(control) {}
				bool HasField(const std::string &name) const;
				bool HasControl(const std::string &name) const;
				bool HasAttribute(const std::string &control, const std::string &attribute) const;
				bool CanSetAttribute(const std::string &control, const std::string &attribute) const;
				bool Event(const std::string &name, std::vector<std::string> &arguments) const;

			private:
				const Panel &m_Panel;
				const PanelControl &m_Control;
			};

			const std::vector<std::string> &Unbound() const { return m_Unbound; }
			size_t ControlCount() const { return m_Controls.size(); }
			PanelControl *Control(size_t index) const
			{
				return m_Controls[index];
			}

		protected:
			void Clear();
			void BuildRepeat(const Spiral::Panels::Node &node, int originX, int originY);
			void BuildChoices(const Spiral::Panels::Node &node, const std::vector<std::vector<PanelControl *> > &choices);
			void ShowRepeats();
			void AlignRepeats();
			void StartCopies(const PanelProperty &count, int before, int after);

			struct Repeat
			{
				const PanelProperty *Count;
				std::vector<std::vector<ControlView *> > Copies;
				std::vector<std::vector<PanelControl *> > Members;
				std::vector<std::pair<std::string, Spiral::Data::ControlValue> > Start;
				long Base;
				int StepX, StepY;
				bool AutoWidth;
				int Shown;
				bool HasCell;
				int CellRight;
				std::string Along;
				PanelControl *Grid;
				int CellMiddle;
				std::vector<int> Shifts;
			};
			int RepeatCount(const Repeat &repeat) const;
			std::vector<Repeat> m_Repeats;
			const Spumoni::JSON *m_AutoWidth;
			std::vector<Spumoni::JSON *> m_Owned;

			struct Bounds
			{
				int X, Y, W, H;
			};
			struct Placed
			{
				PanelControl *Control;
				Bounds Drawn;
				bool Repeated;
			};
			void Place(PanelControl &control);
			void Arrange();
			std::vector<Placed> m_Placed;
			int m_Width, m_Height, m_MinWidth, m_MinHeight;
			int m_Padding, m_RepeatWidth;
			int m_GrownWidth, m_GrownHeight;
			bool m_Arranged, m_InContainer, m_InSettings;

			struct PanelLayout
			{
				std::string Name;
				int Width, Height, MinWidth, MinHeight;
				std::map<std::string, Bounds> Controls;
			};
			void ReadLayouts(const Spumoni::JSON &panel);
			std::vector<PanelLayout> m_Layouts;
			size_t m_Layout;
			struct PanelMode
			{
				std::string Name, Property;
				double Value;
			};
			void ReadModes(const Spumoni::JSON &panel);
			std::vector<PanelMode> m_Modes;
			size_t m_Mode;

			struct PanelInput
			{
				bool Required, Starts, Offered;
				std::string Property;
			};
			void ReadInputs(const Spumoni::JSON &panel);
			std::map<int, PanelInput> m_Inputs;

			struct Range
			{
				Spiral::Data::RangeConstraint Rule;
				const PanelProperty *Property[Spiral::Data::RangeConstraint::Parts];
				Spiral::Data::Handlers Writes[Spiral::Data::RangeConstraint::Parts];
			};
			void ReadConstraints(const Spumoni::JSON *constraints);
			void Send(PanelControl &control, const Range &range, Spiral::Data::RangeConstraint::Part part,
				double value);
			std::vector<Range> m_Ranges;

			struct Choices
			{
				long Minimum, Maximum;
				std::vector<PanelControl *> Buttons;
			};
			std::vector<Choices> m_Choices;

			void Bind();
			void BuildSources(const Spumoni::JSON &panel);
			void FollowRows(Spiral::Data::DataSource &moved);
			std::map<std::string, Spiral::Data::RowSource *> m_Rows;
			std::map<std::string, long> m_RowFirst;
			const Spumoni::JSON *m_Sources;
			Spiral::Data::DataSource &SourceOf(const PanelProperty &property) const;
			PanelHost &m_Host;
			PanelSource *m_Source;
			Spiral::Data::MemorySource *m_State;
			std::vector<std::string> m_Unsaved;
			Spiral::Data::Binder m_Binder;
			std::map<std::string, PanelProperty *> m_Properties;
			std::vector<PanelControl *> m_Controls;
			std::vector<std::string> m_Unsupported;
			bool m_Building;
			std::vector<std::string> m_Unbound;
			std::string m_Title, m_Icon, m_Help;
			long m_PluginId;
			bool m_Loading;
			bool m_Patch;
		};
	}
}

#endif
