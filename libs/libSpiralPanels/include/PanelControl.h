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
#ifndef SPIRAL_PANELS_PANEL_CONTROL_H
#define SPIRAL_PANELS_PANEL_CONTROL_H

#include "Binding.h"
#include "Handlers.h"
#include "ValueRule.h"
#include "ControlView.h"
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
		class Panel;
		class PanelProperty;

		class PanelConverter;

		class PanelControl: public Spiral::Data::Bindable
		{
		public:
			struct Event
			{
				const char *name;
				const char *arguments[8];
			};

			enum Edge
			{
				LeftEdge = 1,
				TopEdge = 2,
				RightEdge = 4,
				BottomEdge = 8,
				AllEdges = 15
			};

			virtual ~PanelControl();

			const std::string &Name() const { return m_Name; }
			unsigned Anchors() const { return m_Anchors; }
			bool Fits() const { return m_Fits; }
			virtual bool Wants(int &, int &) { return false; }
			virtual bool ColumnMiddle(int, int &) { return false; }
			ControlView *View() const { return m_View; }
			int X() const { return m_X; }
			int Y() const { return m_Y; }
			int W() const { return m_W; }
			int H() const { return m_H; }
			unsigned Colour() const { return GUIColour(); }
			bool Toggles() const { return m_Toggle; }
			const Panel &Owner() const { return m_Panel; }
			const std::string &RowSourceName() const { return m_RowSource; }
			virtual void RowMoved() {}
			virtual bool Chooses() const { return false; }
			virtual bool Selects(double value) const { return value != 0; }

			virtual void Load() {}
			virtual void Refresh();
			virtual void Tick();
			virtual void CopyShown(bool) {}
			void Send(const Spiral::Data::Handlers &writes, double value);
			virtual void ExchangeShown(PanelControl &) {}
			void ReadHandlers();
			void VerifyBindings();
			virtual void SetAttribute(const std::string &attribute, double value);
			virtual bool GetAttribute(const std::string &attribute, double &value) const;
			virtual const Spiral::Data::Attribute *FindAttribute(const std::string &name) const;
			virtual const Spiral::Data::Attribute *ValueAttribute() const;
			virtual bool GetAttribute(const Spiral::Data::Attribute &attribute, Spiral::Data::ControlValue &out) const;
			virtual bool SetAttribute(const Spiral::Data::Attribute &attribute,
				const Spiral::Data::ControlValue &value);
			void BindAttributes(Spiral::Data::Binder &binder, Spiral::Data::DataSource &source,
				Spiral::Data::DataSource *state);
			void BindTo(Spiral::Data::Binder &binder, Spiral::Data::DataSource &source);
			const PanelProperty *Property() const { return m_Property; }
			bool Bound() const
			{
				return m_Binding != NULL;
			}

			bool DependsOn(const PanelProperty &property) const;
			void Reload();
			virtual bool Drivable() const;
			void ResetDrive()
			{
				m_DrivenOn = false;
			}

			virtual bool Drive(double amount);

			static std::string TextOf(const Spumoni::JSON *node);
			static double NumberOf(const Spumoni::JSON *node, double fallback);
			bool HasHandlers() const
			{
				return !m_Handlers.Empty();
			}

			bool Handles(const std::string &event) const
			{
				return m_Handlers.Has(event);
			}

		protected:
			PanelControl(Panel &panel, const Spumoni::JSON &node);

			bool SnapshotInput(const char *name, std::string &key);
			void NumberInput(const char *name, double &value);
			void Adopt(ControlView *view);
			unsigned GUIColour() const;
			void Commit(double value);
			virtual void Store(double value);
			void CommitText(const std::string &text);
			double Value() const;
			double Physical() const;
			std::string Text() const;
			bool LinkedValue(double &value) const;
			double Mapped(double value) const;
			double Unmapped(double value) const;
			double Scale() const;
			bool IsToggle() const { return m_Toggle; }
			virtual void DeclareEvents(std::vector<Event> &out) const;
			bool DeclaresEvent(const std::string &name) const;
			void Fire(const std::string &event, double value, const std::string &text = std::string());
			void Fire(const std::string &event, const Spiral::Data::Handlers::Arguments &arguments);
			virtual void Fired(double physical, const std::string &text);
			static std::string TextOfNumber(double value);

			Panel &m_Panel;
			std::string m_Name;
			std::string m_RowSource, m_RowField;
			std::string m_MinName, m_MaxName, m_PowerName;
			int m_X, m_Y, m_W, m_H;
			double m_Min, m_Max, m_Step;
			bool m_HasRange;
			const PanelProperty *m_MinProperty, *m_MaxProperty;
			double m_Offset, m_Scale;
			const PanelProperty *m_ScalePower;
			Spiral::Data::ValueRule m_Enabled, m_Visible, m_ValueRule;
			bool m_EnabledBound, m_VisibleBound, m_ValueBound;
			static bool RuleOf(Panel &panel, const Spumoni::JSON *node, const char *attribute, const std::string &owner,
					   Spiral::Data::ValueRule &out, const std::string &rows = std::string());

		private:
			bool ChoiceSelected() const;
			const PanelProperty *NumberProperty(const char *attribute, const std::string &key) const;
			const PanelProperty *ReadLimit(const char *attribute, double &limit, std::string &key);
			unsigned ReadAnchors(const Spumoni::JSON *anchors, const std::string &owner);

			enum Mapping
			{
				Direct,
				Percent,
				Reciprocal,
				SquareRoot,
				SymmetricLog
			};
			double m_LogBase;

			ControlView *m_View;
			const PanelProperty *m_Property;
			std::string m_Tooltip;
			Mapping m_Mapping;
			Spiral::Data::Handlers m_Handlers;
			bool m_Toggle, m_KeepGesture, m_Fits;
			unsigned m_Anchors;
			enum WholeUnits { Fractional, WholeOnWrite, WholeBothWays } m_Whole;
			const Spumoni::JSON *m_Node;
			class HandlerSink;
			friend class HandlerSink;
			struct Input
			{
				Spiral::Data::Attribute Endpoint;
				double *Value;
			};
			std::vector<Input> m_Inputs;
			Spiral::Data::Binding *m_Binding;
			Spiral::Data::ControlValue m_Value;
			bool m_DrivenOn;
			const PanelControl *m_Chooser;
			friend class PanelConverter;
			friend class Panel;
		};
	}
}

#endif
