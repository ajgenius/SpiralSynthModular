// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "FltkTheme.h"
#include "FltkSupport.h"
#include "Fl_LED_Button.H"
#include "Fl_Loop.h"
#include "Fl_SevenSeg.H"
#include "Fl_Trigger.h"
#include "Fl_VU_Meter.h"
#include "Fl_WaveDisplay.H"
#include "JSON.h"
#include "ScopeView.h"
#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Output.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>
#include <cstring>

namespace Spiral
{
	namespace Panels
	{
		namespace
		{
			class NumericOutput: public Fl_Output
			{
			public:
				NumericOutput(int x, int y, int w, int h) : Fl_Output(x, y, w, h) {}

				void draw()
				{
					const int inset = w() < 48 ? w() / 12 : 6;
					draw_box();
					fl_font(textfont(), textsize());
					fl_color(active_r() ? textcolor() : fl_inactive(textcolor()));
					fl_draw(value(), x() + inset, y() + 2, w() - 2 * inset, h() - 4,
					        FL_ALIGN_RIGHT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
				}
			};

			class FltkReadout: public FltkView, public virtual ReadoutView
			{
			public:
				explicit FltkReadout(Fl_Output *output): FltkView(output), m_Output(output) {}

				void SetReadout(const std::string &text, int cursor)
				{
					if (cursor < 0 && !std::strcmp(text.c_str(), m_Output->value()))
						return;

					m_Output->value(text.c_str());

					if (cursor >= 0)
#if FL_API_VERSION >= 10400
						m_Output->insert_position(cursor);
#else
						m_Output->position(cursor);
#endif
				}

			private:
				Fl_Output *m_Output;
			};
			ControlView *MakeLCD(PanelControl &control, const Spumoni::JSON &node)
			{
				const Spumoni::JSON *flag = node.Get("output");
				const bool readOnly = flag && flag->GetType() == Spumoni::JSON::Boolean && flag->AsBool();
				Fl_Output *output = readOnly && node.Get("format")
					? new NumericOutput(control.X(), control.Y(), control.W(), control.H())
					: new Fl_Output(control.X(), control.Y(), control.W(), control.H());
				const FltkLook look = FltkTheme::For(control, "LCD", node, "", FltkTheme::SizeText);
				look.Apply(output);
				look.ApplyText(output);
				if (readOnly)
					output->set_output();

				return new FltkReadout(output);
			}

			ViewRegistry::Entry s_LCD("LCD", &MakeLCD);
		}
	}
}
