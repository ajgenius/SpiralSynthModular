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
#ifndef SPIRAL_PANELS_PANEL_WINDOW_H
#define SPIRAL_PANELS_PANEL_WINDOW_H

#include "ClassicCurvePanel.h"
#include "SpiralPluginGUI.h"
#include "DataSource.h"
#include <map>
#include <string>

class Fl_Button;

namespace Spiral
{
	namespace Core
	{
		class StateValue;
		struct DeviceClass;
	}
}

namespace Spiral
{
	namespace Panels
	{
		class Panel;
		class FltkPanel;

		class PanelWindow: public SpiralPluginGUI
		{
		public:
			static PanelWindow *Create(SpiralPlugin *plugin, const Spiral::Core::DeviceClass &device);
			static void Provide();

			virtual void UpdateValues(SpiralPlugin *plugin);
			virtual void Update();

			Panel *GetPanel() const { return m_Panel; }
			void SaveState(std::map<std::string, Spiral::Core::StateValue> &state) const;
			void LoadState(const std::map<std::string, Spiral::Core::StateValue> &state);
			SpiralPlugin *Plugin() const;
			void SetLayout(size_t index);
			void OfferModes();
			void SetConfigAction(Fl_Callback *action, void *data);
			void SetConfigAction(Fl_Callback *action, void *data, const char *tooltip);
			void SetMode(size_t index);

		protected:
			PanelWindow(int w, int h, SpiralPlugin *plugin);
			static void NextLayout(Fl_Widget *widget, void *data);
			static void NextMode(Fl_Widget *widget, void *data);
			Fl_Button *m_Layout;
			Fl_Button *m_Mode;
			Fl_Button *m_Config;
			std::string m_ConfigControl;
			Fl_Button *ConfigButton();
			Fl_Widget *ConfigWidget() const;
			void LayoutHeader();
			static void OpenConfig(Fl_Widget *widget, void *data);

			static SpiralGUIType *CreateForDevice(SpiralPlugin *plugin, const Spiral::Core::DeviceClass &device);

			virtual const std::string GetHelpText(const std::string &loc);
			virtual const std::string GetTitle();
			virtual const std::string GetIcon();

			void Fit();
			static FltkPanel *Build(SpiralPlugin *plugin, const std::string &panel, const std::string &documentPath,
					bool &generated, std::string &config, bool whole = false);
			void Rebuild();
			Spiral::Core::ClassicEnvelope *m_Envelope;
			ClassicCurvePanel *m_Curve;
			FltkPanel *m_Host;
			Panel *m_Panel;
			int m_Inputs, m_Outputs, m_Height;
			std::string m_Document;
			std::string m_DocumentPath;
			bool m_Generated;
			unsigned m_Generation;
			std::map<std::string, Spiral::Data::ControlValue> m_State;
		};
	}
}

#endif
