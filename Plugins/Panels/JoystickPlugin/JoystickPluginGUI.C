/*  JoystickPlugin
 *  Copyleft (C) 2002 William Bland <wjb@abstractnonsense.com>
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
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/
#include "JoystickPlugin.h"
#include "SpiralPluginGUI.h"
#include "SpiralIcon.xpm"
#include "config.h"
#include <FL/fl_draw.H>
#include <FL/Fl_Box.H>
#include <cstdio>
#include <algorithm>

namespace {
class StickPad : public Fl_Widget
{
	enum Drag { NONE, XY, Z };
	Drag m_Drag;
	int Left() const
	{
		return x() + 18;
	}

	int Right() const
	{
		return x() + w() - 70;
	}

	int Top() const
	{
		return y() + 14;
	}

	int Bottom() const
	{
		return y() + h() - 15;
	}

	int Slider() const
	{
		return x() + w() - 26;
	}

	static float Limit(float a)
	{
		return std::max(-1.f, std::min(a, 1.f));
	}

	void Move() {
		if (m_Drag == NONE)
			return;

		float v=Limit(2.f*(Fl::event_y()-Top())/(Bottom()-Top())-1);
		if (m_Drag == XY)
		{
			state.axis[0]=Limit(2.f*(Fl::event_x()-Left())/(Right()-Left())-1);
			state.axis[1]=v;
		} else state.axis[2]=-v;
		do_callback();
	}
public:
	JoystickPlugin::State state;
	bool spring;
	unsigned keys;
	Fl_Color trace, marker, indicator, selection;

	StickPad(int x, int y, int w, int h) :
		Fl_Widget(x, y, w, h), m_Drag(NONE), spring(false), keys(0),
		trace(FL_GREEN), marker(FL_DARK_YELLOW), indicator(FL_YELLOW), selection(FL_WHITE)
	{
		box(FL_UP_BOX);
		tooltip("Drag for X/Y. Scroll or drag the Z slider. Click the pad to play buttons with keys 1, 2 and 3.");
	}

	void draw() {
		draw_box();
		fl_push_clip(x()+3,y()+3,w()-6,h()-6);
		const int l=Left(),r=Right(),t=Top(),b=Bottom(),cx=(l+r)/2,cy=(t+b)/2;

		for (int i = 0; i <= 8; ++i)
		{
			fl_color(i==4 ? indicator : marker);
			int a=l+(r-l)*i/8, d=t+(b-t)*i/8;
			fl_line(a,t,a,b);
			fl_line(l,d,r,d);
		}

		fl_font(FL_HELVETICA_BOLD,11);
		fl_color(trace);
		fl_draw("X",r+4,cy+4);
		fl_draw("Y",cx-4,t-2);
		int u=cx+int(state.axis[0]*(r-l)/2),v=cy+int(state.axis[1]*(b-t)/2);
		fl_line(l,v,r,v);
		fl_line(u,t,u,b);
		fl_pie(u-7,v-7,15,15,0,360);
		fl_color(color());
		fl_pie(u-3,v-3,7,7,0,360);
		const int z=Slider();
		fl_color(trace);
		fl_draw("Z",z-4,t-2);
		fl_color(marker);
		fl_line(z,t,z,b);
		for (int i = 0; i <= 8; ++i)
		{
			int ytick=t+(b-t)*i/8;
			int tick=i%4 ? 4 : 10;
			fl_line(z-tick,ytick,z+tick,ytick);
		}

		fl_color(indicator);
		int thumb=cy-int(state.axis[2]*(b-t)/2);
		fl_rectf(z-13,thumb-3,27,7);
		if (Fl::focus() == this)
		{
			fl_color(selection);
			fl_rect(x()+3,y()+3,w()-6,h()-6);
		}
		fl_pop_clip();
	}

	int handle(int event) {
		switch (event)
		{
		case FL_ENTER:
			return 1;
		case FL_FOCUS:
			redraw();
			return 1;
		case FL_PUSH:
			if (Fl::event_button() != FL_LEFT_MOUSE)
				return 0;

			Fl::focus(this);
			m_Drag=Fl::event_x()>Right()+20 ? Z : XY;
			Move();
			return 1;
		case FL_DRAG:
			Move();
			return 1;
		case FL_RELEASE:
			if (spring && m_Drag == XY)
				state.axis[0] = state.axis[1] = 0;
			m_Drag=NONE;
			do_callback();
			return 1;
		case FL_MOUSEWHEEL:
			state.axis[2]=Limit(state.axis[2]-.05f*Fl::event_dy());
			do_callback();
			return 1;
		case FL_KEYDOWN: case FL_KEYUP: {
			int key=Fl::event_key()-'1';

			if (key < 0 || key > 2)
				return 0;

			if (event == FL_KEYDOWN)
			{
				if (Fl::event_state(FL_CTRL | FL_ALT | FL_META))
					return 0;

				keys|=1u<<key;
			}
			else
				keys &= ~(1u << key);
			do_callback();
			return 1;
		}
		case FL_HIDE: case FL_UNFOCUS:
			keys=0;
			if (spring && m_Drag == XY)
				state.axis[0] = state.axis[1] = 0;
			m_Drag=NONE;
			do_callback();
			return 1;
		default:
			return Fl_Widget::handle(event);
		}
	}
};

class JoystickGUI : public SpiralPluginGUI
{
	JoystickPlugin *m_Plugin;
	StickPad *m_Pad;
	Fl_Button *m_Invert[3], *m_Button[3], *m_Spring, *m_Centre;
	Fl_Box *m_Values[3];
	void Send() {
		JoystickPlugin::State &s = m_Pad->state;
		s.buttons=m_Pad->keys;
		for (int i = 0; i < 3; ++i)
		{
			s.invert[i]=m_Invert[i]->value();
			if (m_Button[i]->value())
				s.buttons |= 1u << i;
			Fl_Boxtype held=(m_Pad->keys & (1u<<i)) ? FL_PLASTIC_DOWN_BOX : FL_PLASTIC_UP_BOX;

			if (m_Button[i]->box() != held)
			{
				m_Button[i]->box(held);
				m_Button[i]->redraw();
			}

			char value[32];
			snprintf(value,sizeof value,"%c   %+.3f",'X'+i,s.Value(i));
			m_Values[i]->copy_label(value);
		}

		m_Plugin->SetController(s);
		m_Pad->redraw();
	}

	static void Changed(Fl_Widget *w,void *data) {
		JoystickGUI *self = static_cast<JoystickGUI *>(data);
		self->m_Pad->spring=self->m_Spring->value();
		if (w==self->m_Centre)
			std::fill(self->m_Pad->state.axis, self->m_Pad->state.axis + 3, 0.f);
		self->Send();
	}

	Fl_Button *Button(int x,int y,int width,const char *label,bool toggle,Fl_Color colour) {
		Fl_Button *b = new Fl_Button(x,y,width,23,label);
		b->labelsize(10);
		b->box(FL_PLASTIC_UP_BOX);
		b->color(colour);
		b->selection_color(colour);
		b->type(toggle ? FL_TOGGLE_BUTTON : FL_NORMAL_BUTTON);
		b->callback(Changed,this);

		return b;
	}
public:
	JoystickGUI(JoystickPlugin *p): SpiralPluginGUI(p->GetPluginInfo().Width,
		p->GetPluginInfo().Height,p,p->GetChannelHandler()),m_Plugin(p) {
		const HostInfo *info=p->GetHostInfo();
		m_Pad=new StickPad(7,18,w()-14,180);
		m_Pad->color(info->SCOPE_BG_COLOUR);
		m_Pad->trace=info->SCOPE_FG_COLOUR;
		m_Pad->marker=info->SCOPE_MRK_COLOUR;
		m_Pad->indicator=info->SCOPE_IND_COLOUR;
		m_Pad->selection=info->SCOPE_SEL_COLOUR;
		m_Pad->callback(Changed,this);
		const char *invert[]={"Invert X","Invert Y","Invert Z"};
		const char *buttons[]={"Button 1","Button 2","Button 3"};

		for (int i = 0; i < 3; ++i)
		{
			int left=7+i*115;
			m_Values[i]=new Fl_Box(left,202,112,22);
			m_Values[i]->box(FL_PLASTIC_DOWN_BOX);
			m_Values[i]->color(FL_BACKGROUND2_COLOR);
			m_Values[i]->labelsize(10);
			m_Invert[i]=Button(left,228,112,invert[i],true,info->GUI_COLOUR);
			m_Button[i]=Button(left,255,112,buttons[i],false,info->GUI_COLOUR);
			m_Button[i]->when(FL_WHEN_CHANGED);
		}

		m_Spring=Button(7,284,112,"Spring X/Y",true,info->GUI_COLOUR);
		m_Centre=Button(122,284,112,"Centre",false,info->GUI_COLOUR);
		Fl_Box *hint = new Fl_Box(237,284,112,23,"Wheel for Z");
		hint->labelsize(10);
		end();
		Send();
	}

	void UpdateValues(SpiralPlugin *) {}
	const std::string GetHelpText(const std::string &) {
		return "Drag the pad for X and Y. Drag the slider or scroll over the pad for Z.\n"
		       "Spring returns X and Y to zero on release. Centre resets all three axes.\n"
		       "Hold a button or focus the pad and hold keys 1, 2 and 3 together.\n"
		       "Inversion changes the output polarity. All controls start neutral on load.";
	}
};
}

extern "C" {
const char *SpiralPlugin_GetHostVersion() { return PACKAGE_VERSION; }
const char *SpiralPlugin_GetHostABI() { return SSM_HOST_ABI; }
int SpiralPlugin_GetType() { return SPIRAL_PLUGIN_TYPE_EDITOR; }
int SpiralPlugin_GetID() { return 112; }
const char **SpiralPlugin_GetIcon() { return SpiralIcon_xpm; }
SpiralGUIType *SpiralPlugin_CreateGUI(SpiralPlugin *plugin)
{
	return new JoystickGUI(static_cast<JoystickPlugin *>(plugin));
}
}
