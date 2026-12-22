/*  SpiralSound
 *  Copyleft (C) 2001 David Griffiths <dave@pawfal.org>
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
#include "ComplexEnvelopePlugin.h"
#include "SpiralPluginGUI.h"
#include "Fl_Knob.H"
#include "SpiralIcon.xpm"
#include "config.h"
#include <FL/fl_draw.H>
#include <FL/Fl_Box.H>
#include <cstdio>
#include <cmath>

namespace {
class Fl_Envelope : public Fl_Widget
{
	typedef EnvelopeShape::Point Point;
	int m_Drag, m_Hover, m_Selected, m_Cursor;

	static bool Before(float x, const Point &point)
	{
		return x < point.x;
	}
	int Width() const
	{
		return w() - 54;
	}

	int Height() const
	{
		return h() - 64;
	}

	int X(float t) const
	{
		return x() + 34 + int(t * Width() + .5f);
	}

	int Y(float v) const
	{
		return y() + 12 + Height() - int(v * Height() + .5f);
	}

	static float Unit(float value)
	{
		return std::max(0.f, std::min(value, 1.f));
	}

	static Fl_Color Face()
	{
		return fl_rgb_color(14, 51, 14);
	}

	static Fl_Color Grid()
	{
		return fl_rgb_color(92, 102, 20);
	}

	static Fl_Color Axis()
	{
		return fl_rgb_color(204, 204, 20);
	}

	static Fl_Color Ink() { return FL_WHITE; }
	static Fl_Color Anchor()
	{
		return fl_rgb_color(255, 140, 38);
	}

	static Fl_Color Cursor()
	{
		return fl_rgb_color(255, 209, 15);
	}

	int Nearest(int x,int y) const {
		int best=-1, distance=65;
		for (size_t i = 0; i < shape.points.size(); ++i)
		{
			int dx=X(shape.points[i].x)-x, dy=Y(shape.points[i].y)-y;
			int d=dx*dx+dy*dy;
			if (d < distance)
			{
				best = int(i);
				distance = d;
			}
		}

		return best;
	}

	void Line(const std::vector<Point> &points,Fl_Color color,int width) {
		fl_color(color);
		fl_line_style(FL_SOLID,width);
		Point last;

		for (size_t i = 0; i < points.size(); ++i)
		{
			const Point &p = points[i];
			fl_line(X(last.x),Y(last.y),X(p.x),Y(p.y));
			last=p;
		}

		fl_line_style(0);
	}

	void Handle(int index,bool highlight) {
		const Point &point = shape.points[index];
		int a=X(point.x), b=Y(point.y);
		bool control=shape.bezier && index%3 && index/3<((shape.points.size()-1)/3);

		if (highlight)
		{
			fl_color(FL_WHITE);
			fl_arc(a-8,b-8,17,17,0,360);
		}

		fl_color(Face());
		if (control)
			fl_rectf(a - 5, b - 5, 11, 11);
		else
			fl_pie(a - 6, b - 6, 13, 13, 0, 360);
		fl_color(highlight ? FL_WHITE : control ? Axis() : Anchor());
		if (control)
			fl_rectf(a - 3, b - 3, 7, 7);
		else
			fl_pie(a - 4, b - 4, 9, 9, 0, 360);
	}
public:
	EnvelopeShape shape;
	Fl_Envelope(int x,int y,int w,int h): Fl_Widget(x,y,w,h) {
		tooltip("Drag a point to move. Alt-click or middle-click to add. Ctrl-click or right-click to delete.");
	}

	void Load(EnvelopeShape s) {
		shape.Swap(s);
		m_Drag=m_Hover=m_Selected=m_Cursor=-1;
		redraw();
	}

	void Playhead(float t) {
		int pixel=t<0 ? -1 : int(Unit(t)*Width());
		if (m_Cursor != pixel)
		{
			m_Cursor = pixel;
			redraw();
		}
	}

	void draw() {
		draw_box(FL_PLASTIC_DOWN_BOX,Face());
		fl_push_clip(x()+2,y()+2,w()-4,h()-4);
		fl_color(Face());
		fl_rectf(x()+2,y()+2,w()-4,h()-4);
		fl_font(FL_HELVETICA,10);
		const Fl_Color ink=Ink();
		char buf[96];

		for (int i = 0; i <= 4; ++i)
		{
			float v=i/4.f;
			fl_color(i==2 ? Axis() : Grid());
			fl_line(X(0),Y(v),X(1),Y(v));
			fl_color(Grid());
			fl_line(X(v),Y(0),X(v),Y(1));
			fl_color(ink);
			snprintf(buf,sizeof buf,"%.2f",v);
			fl_draw(buf,x()+6,Y(v)+4);
			bool ms=shape.length<1;
			snprintf(buf,sizeof buf,ms ? "%.1f ms" : "%.2f s",v*shape.length*(ms?1000:1));
			fl_draw(buf,std::min(x()+w()-int(fl_width(buf))-3,X(v)-int(fl_width(buf)/2)),Y(0)+17);
		}

		if (shape.bezier)
			Line(shape.points, Axis(), 1);
		Line(shape.lines,Ink(),2);
		if (m_Cursor >= 0)
		{
			fl_color(Cursor());
			int cx=X(0)+m_Cursor;
			fl_line(cx,Y(1),cx,Y(0));
			fl_polygon(cx-4,Y(1)-5,cx+4,Y(1)-5,cx,Y(1));
		}

		const int active=m_Hover>=0 ? m_Hover : m_Selected;
		for (int i=0;i<int(shape.points.size());++i)
			if (i != active)
				Handle(i, false);
		fl_color(fl_color_average(Face(),FL_BLACK,.67f));
		fl_rectf(x()+2,y()+h()-26,w()-4,24);
		fl_color(ink);
		fl_font(FL_HELVETICA,12);
		if (active >= 0)
		{
			Handle(active,true);
			const EnvelopeShape::Point &p = shape.points[active];
			snprintf(buf, sizeof buf, "Point %d / %zu       Time %.4f s       Level %.3f", active + 1,
				shape.points.size(), p.x * shape.length, p.y);
		} else {
			snprintf(buf,sizeof buf,"%zu point%s       Alt-click to add       Right-click to remove",
			         shape.points.size(),shape.points.size()==1 ? "" : "s");
		}

		fl_color(ink);
		fl_draw(buf,x()+10,y()+h()-9);
		fl_pop_clip();
	}

	int handle(int event) {
		int mx=Fl::event_x(),my=Fl::event_y();
		std::vector<Point> &points = shape.points;
		Point p(Unit(float(mx - X(0)) / Width()), Unit(float(Y(0) - my) / Height()));

		switch (event)
		{
		case FL_ENTER: case FL_MOVE: case FL_LEAVE: {
			int hit=event==FL_LEAVE ? -1 : Nearest(mx,my);
			if (m_Hover != hit)
			{
				m_Hover = hit;
				redraw();
			}
			return 1;
		}
		case FL_PUSH:
			if (mx < X(0) - 8 || mx > X(1) + 8 || my < Y(1) - 8 || my > Y(0) + 8)
				return 1;

			m_Drag=-1;
			m_Selected=Nearest(mx,my);
			if (Fl::event_button() == FL_MIDDLE_MOUSE || Fl::event_state(FL_ALT))
			{
				std::vector<Point>::iterator it =
				    std::upper_bound(points.begin(), points.end(), p.x, Before);
				m_Selected=int(it-points.begin());
				points.insert(it,p);
				m_Drag=m_Selected;
			} else if (m_Selected>=0 && (Fl::event_button()==FL_RIGHT_MOUSE || Fl::event_state(FL_CTRL))) {
				points.erase(points.begin()+m_Selected);
				m_Selected=-1;
			} else {
				m_Drag=m_Selected;
				m_Hover=m_Selected;
				redraw();
				return 1;
			}

			m_Hover=m_Selected;
			break;
		case FL_DRAG:
			if (m_Drag < 0)
				return 1;

			if (m_Drag > 0)
				p.x = std::max(p.x, points[m_Drag - 1].x);
			if (m_Drag + 1 < int(points.size()))
				p.x = std::min(p.x, points[m_Drag + 1].x);
			points[m_Drag]=p;
			break;
		case FL_RELEASE:
			m_Drag=-1;

			return 1;
		default:
			return Fl_Widget::handle(event);
		}
		do_callback();
		return 1;
	}
};

class ComplexEnvelopePluginGUI : public SpiralPluginGUI
{
	ComplexEnvelopePlugin *m_Plugin;
	Fl_Envelope *m_Envelope;
	Fl_Button *m_Type;
	Fl_Knob *m_Length;
	Fl_Box *m_Time;
	void Refresh() {
		char text[48];
		snprintf(text,sizeof text,"Length   %.3f s",m_Envelope->shape.length);
		m_Time->copy_label(text);
		m_Envelope->redraw();
	}

	static void Changed(Fl_Widget *w,void *data) {
		ComplexEnvelopePluginGUI *self = static_cast<ComplexEnvelopePluginGUI *>(data);
		EnvelopeShape &shape = self->m_Envelope->shape;

		if (w == self->m_Type)
			shape.bezier = self->m_Type->value();
		if (w == self->m_Length)
			shape.length = self->m_Length->value();
		shape.Compile();
		self->m_Plugin->Edit(shape);
		self->Refresh();
	}
public:
	ComplexEnvelopePluginGUI(int w,int h,ComplexEnvelopePlugin *o):
		SpiralPluginGUI(w,h,o,o->GetChannelHandler()),m_Plugin(o)
	{
		m_Type=new Fl_Button(8,h-37,106,26,"Bezier Curve");
		m_Type->type(FL_TOGGLE_BUTTON);
		m_Type->labelsize(12);
		m_Type->box(FL_PLASTIC_UP_BOX);
		m_Type->color(o->GetHostInfo()->GUI_COLOUR);
		m_Type->selection_color(o->GetHostInfo()->GUI_COLOUR);
		m_Type->callback(Changed,this);
		m_Length=new Fl_Knob(w-49,h-45,40,40);
		m_Length->color(o->GetHostInfo()->GUI_COLOUR);
		m_Length->range(.001,5);
		m_Length->step(.001);
		m_Length->callback(Changed,this);
		m_Time=new Fl_Box(w-176,h-38,120,27);
		m_Time->box(FL_PLASTIC_DOWN_BOX);
		m_Time->color(FL_BACKGROUND2_COLOR);
		m_Time->labelsize(12);
		m_Envelope=new Fl_Envelope(7,18,w-14,h-68);
		m_Envelope->callback(Changed,this);
		end();
		UpdateValues(o);
	}

	void UpdateValues(SpiralPlugin *) {
		m_Envelope->Load(m_Plugin->ReadShape());
		m_Type->value(m_Envelope->shape.bezier);
		m_Length->value(m_Envelope->shape.length);
		Refresh();
	}

	const std::string GetHelpText(const std::string &) override {
		return "Drag points to move them. Alt-click or middle-click to insert. Ctrl-click or right-click to remove.\n"
		       "In Bezier mode the gold squares bend the curve between round anchors.\n"
		       "Hover over a point to read its time and level. Length sets the duration of the entire curve.";
	}

	void Update() {
		if (visible())
			m_Envelope->Playhead(m_Plugin->Playhead());
	}
};
}
extern "C" {
const char *SpiralPlugin_GetHostVersion() { return PACKAGE_VERSION; }
const char *SpiralPlugin_GetHostABI() { return SSM_HOST_ABI; }
int SpiralPlugin_GetType() { return SPIRAL_PLUGIN_TYPE_EDITOR; }
int SpiralPlugin_GetID() { return 33; }
const char **SpiralPlugin_GetIcon() { return SpiralIcon_xpm; }
SpiralGUIType *SpiralPlugin_CreateGUI(SpiralPlugin *plugin)
{
	ComplexEnvelopePlugin *p = static_cast<ComplexEnvelopePlugin *>(plugin);
	return new ComplexEnvelopePluginGUI(p->GetPluginInfo().Width,p->GetPluginInfo().Height,p);
}
}
