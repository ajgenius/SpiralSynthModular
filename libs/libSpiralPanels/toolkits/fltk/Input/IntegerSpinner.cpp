// SPDX-License-Identifier: GPL-2.0-or-later
#include "IntegerSpinner.h"
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace Spiral
{
	namespace Panels
	{
		IntegerSpinner::Entry::Entry(IntegerSpinner &owner, int size):
			Fl_Int_Input(0, 0, 1, 1), m_Owner(owner)
		{
			box(FL_THIN_DOWN_BOX);
			color(FL_BACKGROUND2_COLOR);
			textsize(size);
		}

		void IntegerSpinner::Entry::draw()
		{
			if (Fl::focus() == this)
			{
				Fl_Int_Input::draw();
				return;
			}
			draw_box();
			fl_color(active_r() ? textcolor() : fl_inactive(textcolor()));
			fl_font(textfont(), textsize());
			fl_draw(value(), x() + 1, y(), w() - 2, h(), FL_ALIGN_CENTER | FL_ALIGN_CLIP);
		}

		void IntegerSpinner::Entry::SelectValue()
		{
#if FL_API_VERSION >= 10400
			insert_position(size(), 0);
#else
			position(size(), 0);
#endif
		}

		int IntegerSpinner::Entry::handle(int event)
		{
			if (event == FL_UNFOCUS)
				m_Owner.Commit();
			if (event == FL_KEYDOWN)
			{
				switch (Fl::event_key())
				{
					case FL_Escape:
						m_Owner.ShowValue();
						SelectValue();
						return 1;

					case FL_Enter:
					case FL_KP_Enter:
						m_Owner.Commit();
						SelectValue();

						return 1;

					case FL_Up:
					case FL_Down:
					{
						const int step = Fl::event_state(FL_CTRL) ? m_Owner.Page : m_Owner.Step;
						m_Owner.Advance(Fl::event_key() == FL_Up ? step : -step);
						return 1;
					}
				}
			}

			const bool entering = event == FL_PUSH && Fl::focus() != this;
			const int handled = Fl_Int_Input::handle(event);
			if (entering || event == FL_FOCUS)
				SelectValue();
			return handled;
		}

		IntegerSpinner::ArrowButton::ArrowButton(bool pointsRight):
			Fl_Repeat_Button(0, 0, 1, 1), m_PointsRight(pointsRight)
		{
			box(FL_PLASTIC_UP_BOX);
			down_box(FL_PLASTIC_DOWN_BOX);
			clear_visible_focus();
		}

		void IntegerSpinner::ArrowButton::draw()
		{
			draw_box(value() ? down_box() : box(), color());
			const int left = x() + (w() - 3) / 2;
			const int middle = y() + h() / 2;
			fl_color(active_r() ? FL_FOREGROUND_COLOR : fl_inactive(FL_FOREGROUND_COLOR));
			for (int i = 0; i < 3; ++i)
				fl_rectf(left + (m_PointsRight ? 2 - i : i), middle - i, 1, 2 * i + 1);
		}

		IntegerSpinner::IntegerSpinner(int x, int y, int w, int h, int fontSize):
			Fl_Group(x, y, w, h), Minimum(0), Maximum(100), Step(1), Page(1), m_Value(0), m_FontSize(fontSize),
			m_Entry(*this, fontSize), m_Down(false), m_Up(true)
		{
			end();
			m_Down.callback(Arrow, this);
			m_Up.callback(Arrow, this);
			resize(x, y, w, h);
			ShowValue();
		}

		void IntegerSpinner::resize(int x, int y, int w, int h)
		{
			Fl_Widget::resize(x, y, w, h);
			const int edge = std::min(10, w / 5);
			m_Down.resize(x, y, edge, h);
			m_Up.resize(x + w - edge, y, edge, h);
			m_Entry.textsize(std::min(m_FontSize, std::max(1, 2 * h / 3)));
			m_Entry.resize(x + edge, y, w - 2 * edge, h);
		}

		void IntegerSpinner::ShowValue()
		{
			char text[32];
			snprintf(text, sizeof(text), "%d", m_Value);
			m_Displayed = text;
			if (m_Displayed != m_Entry.value())
				m_Entry.value(text);
		}

		void IntegerSpinner::SetValue(double value)
		{
			m_Value = (int)std::floor(std::max(double(Minimum), std::min(double(Maximum), value)) + 0.5);
			if (Fl::focus() != &m_Entry || m_Displayed == m_Entry.value())
				ShowValue();
		}

		void IntegerSpinner::Change(double value)
		{
			const int previous = m_Value;
			SetValue(value);
			if (previous != m_Value)
				do_callback();
		}

		void IntegerSpinner::Commit()
		{
			const char *draft = m_Entry.value();
			if (m_Displayed != draft)
			{
				char *end;
				const long number = strtol(draft, &end, 10);
				if (end != draft && !*end)
					Change(number);
			}

			ShowValue();
		}

		void IntegerSpinner::Advance(int delta)
		{
			Commit();
			Change(double(m_Value) + delta);
		}

		void IntegerSpinner::Arrow(Fl_Widget *widget, void *data)
		{
			IntegerSpinner *spinner = static_cast<IntegerSpinner *>(data);
			spinner->Advance(widget == &spinner->m_Up ? spinner->Step : -spinner->Step);
		}

		int IntegerSpinner::handle(int event)
		{
			if (event == FL_MOUSEWHEEL && Fl::event_dy())
			{
				Advance(-Fl::event_dy() * Step);
				return 1;
			}
			return Fl_Group::handle(event);
		}
	}
}
