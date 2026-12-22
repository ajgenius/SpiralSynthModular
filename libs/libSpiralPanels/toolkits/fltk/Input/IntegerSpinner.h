// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_INTEGER_SPINNER_H
#define SPIRAL_PANELS_INTEGER_SPINNER_H
#include <FL/Fl_Group.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Repeat_Button.H>
#include <string>

namespace Spiral
{
	namespace Panels
	{
		class IntegerSpinner: public Fl_Group
		{
		public:
			IntegerSpinner(int x, int y, int w, int h, int fontSize);
			int Minimum, Maximum, Step, Page;
			int Value() const { return m_Value; }
			void SetValue(double value);
			void Change(double value);
			void ButtonColor(Fl_Color color)
			{
				m_Down.color(color);
				m_Up.color(color);
			}

			void resize(int x, int y, int w, int h);
			int handle(int event);

		private:
			class Entry: public Fl_Int_Input
			{
			public:
				Entry(IntegerSpinner &owner, int size);
				int handle(int event);
				void draw();

			private:
				IntegerSpinner &m_Owner;
				void SelectValue();
			};
			class ArrowButton: public Fl_Repeat_Button
			{
			public:
				explicit ArrowButton(bool pointsRight);
				void draw();

			private:
				bool m_PointsRight;
			};

			int m_Value, m_FontSize;
			std::string m_Displayed;
			Entry m_Entry;
			ArrowButton m_Down, m_Up;
			void ShowValue();
			void Commit();
			void Advance(int direction);
			static void Arrow(Fl_Widget *widget, void *data);
		};
	}
}
#endif
