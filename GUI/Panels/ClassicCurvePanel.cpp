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
#include "ClassicCurvePanel.h"
#include "ClassicEnvelope.h"
#include "PanelRegistry.h"
#include "SpiralPluginGUI.h"
#include "Fl_Knob.H"
#include "Fl_LED_Button.H"
#include "Fl_Plastic_Counter.H"
#include <algorithm>
#include <FL/fl_draw.H>
#include <FL/Fl_Box.H>
#include <cstdio>
#include <cmath>

using Spiral::Core::ClassicEnvelope;
using Spiral::Core::EnvelopeShape;

namespace {
class ClassicPlot : public Fl_Widget
{
	using Point=EnvelopeShape::Point;
	int m_Drag=-1, m_Hover=-1, m_Selected=-1, m_Cursor=-1;
	int Width() const
	{
		return w() - 54;
	}

	int Height() const
	{
		return h() - 38;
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
		Point last={0,0};

		for (const auto &p : points)
		{
			fl_line(X(last.x),Y(last.y),X(p.x),Y(p.y));
			last=p;
		}

		fl_line_style(0);
	}

	void Handle(int index,bool highlight) {
		const auto &point=shape.points[index];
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

	void Label(int index) {
		const auto &p=shape.points[index];
		char text[96];
		snprintf(text,sizeof text,"Point %d of %zu   %.4f s   level %.3f",index+1,shape.points.size(),
		         p.x*shape.length,p.y);
		fl_font(FL_HELVETICA,10);
		const int width=int(fl_width(text))+10, height=16, a=X(p.x), b=Y(p.y);
		int left=a+10, top=b-26;

		if (left + width > x() + w() - 4)
			left = a - 10 - width;
		if (top < y() + 4)
			top = b + 10;
		fl_color(fl_color_average(Face(),FL_BLACK,.5f));
		fl_rectf(left,top,width,height);
		fl_color(Grid());
		fl_rect(left,top,width,height);
		fl_color(Ink());
		fl_draw(text,left+5,top,width-10,height,FL_ALIGN_LEFT);
	}

	float Span(const Point &a,const Point &b) const {
		const float dx=(b.x-a.x)*Width(), dy=(b.y-a.y)*Height();
		return dx*dx+dy*dy;
	}

	static Point Mid(const Point &a,const Point &b) { return {(a.x+b.x)/2,(a.y+b.y)/2}; }
public:
	EnvelopeShape shape;
	bool Split() {
		auto &p=shape.points;

		if (p.empty())
		{
			p.push_back({0, 0});
			return true;
		}

		if (p.size() == 1)
		{
			p.insert(p[0].x<1 ? p.end() : p.begin(),{p[0].x<1 ? 1.f : 0.f,p[0].y});
			return true;
		}

		const size_t step=shape.bezier && p.size()>=4 ? 3 : 1;
		size_t at=0;
		float longest=-1;

		for (size_t i=0;i+step<p.size();i+=step)
			if ((p[i + step].x - p[i].x) * Width() >= 2 && Span(p[i], p[i + step]) > longest)
			{
				longest=Span(p[i],p[i+step]);
				at=i;
			}

		if (longest < 0)
			return false;

		if (step == 1)
		{
			p.insert(p.begin()+at+1,Mid(p[at],p[at+1]));
			return true;
		}

		const Point a=p[at], b=p[at+1], c=p[at+2], d=p[at+3];
		const Point ab=Mid(a,b), bc=Mid(b,c), cd=Mid(c,d), abc=Mid(ab,bc), bcd=Mid(bc,cd);
		p[at+1]=ab;
		p[at+2]=abc;
		p.insert(p.begin()+at+3,{Mid(abc,bcd),bcd,cd});

		return true;
	}

	bool Remove() {
		auto &p=shape.points;
		const size_t step=shape.bezier && p.size()>=7 ? 3 : 1;
		size_t at=0;
		float least=-1;

		for (size_t i = step; i + step < p.size(); i += step)
		{
			Point line;
			if (step == 3)
			{
				Point b,c;
				Joined(i,b,c);
				line={(p[i-3].x+3*b.x+3*c.x+p[i+3].x)/8,(p[i-3].y+3*b.y+3*c.y+p[i+3].y)/8};
			} else {
				const Point &a=p[i-1], &e=p[i+1];
				const float t=e.x>a.x ? (p[i].x-a.x)/(e.x-a.x) : .5f;
				line={p[i].x,a.y+t*(e.y-a.y)};
			}

			const float bend=Span(p[i],line);
			if (least < 0 || bend < least)
			{
				least = bend;
				at = i;
			}
		}

		if (least < 0)
			return false;

		if (step == 1)
		{
			p.erase(p.begin()+at);
			return true;
		}

		Point b,c;
		Joined(at,b,c);
		p[at-2]=b;
		p[at+2]=c;
		p.erase(p.begin()+at-1,p.begin()+at+2);

		return true;
	}

	void Joined(size_t i,Point &b,Point &c) const {
		const auto &p=shape.points;
		const Point &a=p[i-3], &d=p[i+3];
		b={Unit(2*p[i-2].x-a.x),Unit(2*p[i-2].y-a.y)};
		c={Unit(2*p[i+2].x-d.x),Unit(2*p[i+2].y-d.y)};
		b.x=std::min(b.x,d.x);
		c.x=std::max(c.x,a.x);
		if (b.x > c.x)
			b.x = c.x = (b.x + c.x) / 2;
	}

	void SetCount(size_t count) {
		if (count > shape.points.size())
			Split();
		else if (count < shape.points.size())
			Remove();
		m_Drag=m_Hover=m_Selected=-1;
		redraw();
	}

	ClassicPlot(int x,int y,int w,int h): Fl_Widget(x,y,w,h) {}
	void Load(EnvelopeShape s) {
		shape=std::move(s);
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

	void draw() override {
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
		if (active >= 0)
		{
			Handle(active,true);
			Label(active);
		}
		fl_pop_clip();
	}

	int handle(int event) override {
		int mx=Fl::event_x(),my=Fl::event_y();
		auto &points=shape.points;
		Point p={Unit(float(mx-X(0))/Width()),Unit(float(Y(0)-my)/Height())};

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
				auto it=std::upper_bound(points.begin(),points.end(),p.x,
					[](float x, const Point &v)
					{
						return x < v.x;
					});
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

class CurveControls : public ClassicCurvePanel
{
	ClassicEnvelope *m_Plugin;
	ClassicPlot *m_Envelope;
	Fl_LED_Button *m_Straight, *m_Bezier;
	Fl_Knob *m_Length;
	Fl_Box *m_Time;
	Fl_Counter *m_Count;
	void Refresh() {
		const size_t points=m_Envelope->shape.points.size();
		m_Count->range(2,points+1);
		m_Count->value(points);
		char text[48];
		snprintf(text,sizeof text,"Length   %.3f s",m_Envelope->shape.length);
		m_Time->copy_label(text);
		m_Envelope->redraw();
	}

	static void Changed(Fl_Widget *w,void *data) {
		auto self=static_cast<CurveControls *>(data);
		auto &shape=self->m_Envelope->shape;

		if (w == self->m_Straight || w == self->m_Bezier)
			shape.bezier = self->m_Bezier->value();
		if (w == self->m_Length)
			shape.length = self->m_Length->value();
		if (w == self->m_Count)
			self->m_Envelope->SetCount(size_t(self->m_Count->value()));
		shape.Compile();
		self->m_Plugin->Edit(shape);
		self->Refresh();
	}

	Fl_LED_Button *Mode(int x,int y,const char *label,const char *tip) {
		auto light=new Fl_LED_Button(x,y,80,16,label);
		light->type(FL_RADIO_BUTTON);
		light->down_box(FL_ROUND_DOWN_BOX);
		light->labelsize(10);
		light->align(FL_ALIGN_INSIDE|FL_ALIGN_LEFT);
		light->tooltip(tip);
		light->callback(Changed,this);

		return light;
	}
public:
	CurveControls(int w, int h, ClassicEnvelope *o, Fl_Color colour):
		ClassicCurvePanel(w, h), m_Plugin(o)
	{
		m_Count=new Fl_Plastic_Counter(10,h-39,58,18,"Points");
		m_Count->type(FL_SIMPLE_COUNTER);
		m_Count->color(colour);
		m_Count->labelsize(10);
		m_Count->step(1);
		m_Count->tooltip("How many points the envelope has");
		m_Count->callback(Changed,this);
		m_Straight=Mode(74,h-39,"Straight","Join the points with straight lines");
		m_Bezier=Mode(74,h-23,"Bezier","The gold squares between the round points bend the curve");
		m_Length=new Fl_Knob(w-49,h-45,40,40);
		m_Length->color(colour);
		m_Length->range(.001,5);
		m_Length->step(.001);
		m_Length->callback(Changed,this);
		m_Time=new Fl_Box(w-176,h-38,120,27);
		m_Time->box(FL_PLASTIC_DOWN_BOX);
		m_Time->color(FL_BACKGROUND2_COLOR);
		m_Time->labelsize(12);
		m_Envelope=new ClassicPlot(7,18,w-14,h-68);
		m_Envelope->callback(Changed,this);
		end();
		Reload();
	}

	void Reload() override {
		m_Envelope->Load(m_Plugin->ReadShape());
		m_Straight->value(!m_Envelope->shape.bezier);
		m_Bezier->value(m_Envelope->shape.bezier);
		m_Length->maximum(std::max(5.f, m_Envelope->shape.length));
		m_Length->value(m_Envelope->shape.length);
		Refresh();
	}

	std::string Help() const override {
		return "A breakpoint envelope, drawn rather than dialled.\n\n"
		       "Drag a point to move it; it stays between its neighbours, because the\n"
		       "horizontal axis is time. Alt-click or middle-click in the plot to add a\n"
		       "point there. Ctrl-click or right-click a point to remove it.\n\n"
		       "Straight joins the points with lines. Bezier bends the curve with the\n"
		       "gold squares between the round points. Drag a square to pull the curve.\n"
		       "The first Bezier segment needs four points. Each further segment needs\n"
		       "three more. Unfinished segments stay editable and silent.\n\n"
		       "Points is how many there are. Raising it splits the longest stretch of the\n"
		       "curve; lowering it removes the point that bends the line least, never an end.\n"
		       "A Bezier curve goes three at a time, a whole curve section, so splitting one\n"
		       "leaves its shape as it was.\n\n"
		       "Hover over a point to read its time and level. Length sets the time for\n"
		       "the whole envelope, and the line with the arrow at its top is the playhead.";
	}

	void Update() override {
		if (visible())
			m_Envelope->Playhead(m_Plugin->Playhead());
	}
};
}

ClassicCurvePanel *ClassicCurvePanel::Create(int w, int h, ClassicEnvelope *model, Fl_Color colour)
{
	Fl_Group *parent = Fl_Group::current();
	Fl_Group::current(nullptr);
	auto controls = new CurveControls(w, h, model, colour);
	Fl_Group::current(parent);

	return controls;
}

namespace
{
class ClassicCurveWindow : public SpiralPluginGUI
{
	ClassicCurvePanel *m_Curve;

public:
	ClassicCurveWindow(SpiralPlugin *p, ClassicEnvelope *model):
		SpiralPluginGUI(p->GetPluginInfo().Width, p->GetPluginInfo().Height, p, p->GetChannelHandler())
	{
		m_Curve = ClassicCurvePanel::Create(w(), h(), model, p->GetHostInfo()->GUI_COLOUR);
		add(m_Curve);
		end();
	}

	void UpdateValues(SpiralPlugin *) override { m_Curve->Reload(); }
	void Update() override { m_Curve->Update(); }
	const std::string GetHelpText(const std::string &) override { return m_Curve->Help(); }
};
}

namespace Spiral
{
namespace Panels
{
SpiralGUIType *OpenClassicCurve(SpiralPlugin *plugin, const Core::DeviceClass &)
{
	auto *model = dynamic_cast<Core::ClassicEnvelope *>(plugin);
	return model ? new ClassicCurveWindow(plugin, model) : nullptr;
}
}
}
