// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "Plugins/Devices/SeqPlugin/PatternSource.h"
#include "Fl_EventMap.h"
#include <FL/Fl_Scroll.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <cstdio>

class PatternView: public Fl_Group
{
	static int Flip(int key)
	{
		return 131 - key;
	}

	static bool Black(int key)
	{
		return (0x54a >> (key % 12)) & 1;
	}

	int RowHeight() const { return 8; }
	int Tick() const {
		int px=state.map.pixels;

		while (px < 52)
			px *= 2;
		while (px > 110)
			px /= 2;
		return px;
	}

	int Step() const {
		int px=state.map.gridX>0 ? state.map.gridX : Tick()/4;
		px=std::max(1,px);
		while (px < 6)
			px *= 2;
		return px;
	}

	enum { Keys = 64, Ruler = 20, BlackKey = Keys * 3 / 5 };
	void DrawFace(int X,int Y,int W,int H) const {
		const Fl_Group *g=parent();

		while (g && g->box() == FL_NO_BOX)
			g = g->parent();
		fl_push_clip(X,Y,W,H);
		if (g)
			fl_draw_box(g->box(), g->x(), g->y(), g->w(), g->h(), g->color());
		else {
			fl_color(FL_BACKGROUND_COLOR);
			fl_rectf(X,Y,W,H);
		}
		fl_pop_clip();
	}

	static Fl_Color Natural()
	{
		return fl_rgb_color(216, 216, 216);
	}

	static Fl_Color Accidental()
	{
		return fl_rgb_color(170, 170, 170);
	}

	static Fl_Color Line() { return FL_DARK3; }
	static Fl_Color Octave() { return FL_BLACK; }
	static bool UnderC(int row)
	{
		return row > 0 && Flip(row - 1) % 12 == 0;
	}

	Fl_Scroll *m_Scroll;

	class Grid: public Fl_EventMap
	{
		PatternView &m_Owner;
	public:
		PatternView &Owner() const { return m_Owner; }
		Grid(int x,int y,PatternView &owner): Fl_EventMap(x,y,1000,1000),m_Owner(owner) {
			SetType(MELODY_MAP);
			for (int row = 0; row < 12; ++row)
				GetKeyColMap()[row] = FL_WHITE;
			end();
		}

		void draw() {
			int rh=m_Owner.RowHeight();
			for (int row = 0; row < 132; ++row)
			{
				int line=y()+row*rh;
				if (!fl_not_clipped(x(), line, w(), rh))
					continue;

				fl_color(Black(Flip(row)) ? Accidental() : Natural());
				fl_rectf(x(),line,w(),rh);
				fl_color(Line());
				fl_xyline(x(),line,x()+w()-1);
			}

			const int step=m_Owner.Step();
			fl_color(Line());
			for (int i = 0; i < w(); i += step)
				fl_yxline(x() + i, y(), y() + h() - 1);
			fl_color(Octave());
			for (int row=1;row<132;++row)
				if (UnderC(row))
					fl_xyline(x(), y() + row * rh, x() + w() - 1);
			for (int i = 0; i < children(); ++i)
				draw_child(*child(i));
			const PatternSource::Snapshot &s = m_Owner.state;
			int finish=x()+int(s.length*s.map.pixels);
			fl_color(FL_RED);
			fl_yxline(finish,y(),y()+h()-1);
			if (s.update)
			{
				int cursor=x()+int(s.time*s.map.pixels);
				fl_color(FL_WHITE);
				fl_yxline(cursor,y(),y()+h()-1);
			}
		}
	};
	Grid *m_Grid;
	PatternSource &m_Seq;
	int m_Centered;
	static void Deleted(Fl_Widget *,void *data) {
		Fl_SEvent *note=static_cast<Fl_SEvent *>(data);
		PatternView *view=&static_cast<Grid *>(note->parent())->Owner();
		view->m_Seq.Erase(view->state.pattern,note->GetID());
	}

	static void Edited(Fl_Widget *w,void *) {
		Fl_SEvent *note=static_cast<Fl_SEvent *>(w);
		PatternView *view=&static_cast<Grid *>(note->parent())->Owner();
		view->m_Seq.Edit(view->state.pattern,note->GetID(),
			PatternSource::Note(note->GetStartTime(), Flip(note->GetGroup()), note->GetLengthTime(),
				int(note->GetType())));
	}

	void DrawKey(int key,int top,int bottom,bool down) const {
		const bool black=Black(key);
		const int left=black ? x()+Keys-BlackKey : x(), width=black ? BlackKey : Keys;
		const int face=down || black ? top : top+1;
		fl_draw_box(down ? FL_THIN_DOWN_BOX : FL_THIN_UP_BOX,left,face,width,bottom-face+1,
			down ? FL_RED : black ? FL_BLACK : FL_WHITE);
		fl_color(down ? Line() : FL_BLACK);
		if (face == top)
			fl_xyline(left, top, left + width - 1);
		if (down)
			fl_xyline(left, bottom, left + width - 1);
		if (key % 12 == 0)
		{
			char label[12];
			snprintf(label,sizeof label,"C%d",key/12-1);
			fl_font(FL_HELVETICA,10);
			fl_color(FL_BLACK);
			fl_draw(label,left+Fl::box_dx(FL_THIN_UP_BOX)+3,face,width-6,bottom-face+1,FL_ALIGN_LEFT);
		}
	}
public:
	PatternSource::Snapshot state;
	PatternView(int x,int y,int w,int h,PatternSource &seq): Fl_Group(x,y,w,h),m_Seq(seq), m_Centered(-1) {
		m_Scroll=new Fl_Scroll(x+Keys,y+Ruler,w-Keys,h-Ruler);
		m_Scroll->type(Fl_Scroll::BOTH_ALWAYS);
		m_Scroll->scrollbar.slider(FL_PLASTIC_UP_BOX);
		m_Scroll->scrollbar.color(FL_BACKGROUND_COLOR);
		m_Scroll->hscrollbar.slider(FL_PLASTIC_UP_BOX);
		m_Scroll->hscrollbar.color(FL_BACKGROUND_COLOR);
		m_Grid=new Grid(x+Keys,y+Ruler,*this);
		m_Scroll->end();
		m_Grid->m_Callbacks.cb_DelEvent=Deleted;
		m_Grid->m_Callbacks.cb_NewEvent=Edited;
		m_Grid->m_Callbacks.cb_MoveEvent=Edited;
		end();
	}

	void draw() {
		Fl_Group::draw();
		const int rh=RowHeight(), first=m_Grid->x(), top=m_Grid->y();
		const int right=m_Scroll->scrollbar.x(), bottom=m_Scroll->hscrollbar.y();
		fl_push_clip(x(),y(),w(),h());
		DrawFace(x(),y(),w(),Ruler);
		DrawFace(x(),y()+Ruler,Keys,h()-Ruler);
		DrawFace(right,bottom,m_Scroll->scrollbar.w(),m_Scroll->hscrollbar.h());
		fl_font(FL_HELVETICA,10);
		fl_color(FL_BLACK);
		char now[32];
		snprintf(now,sizeof now,"%.3f s",state.time);
		fl_draw(now,x()+2,y(),Keys-2,Ruler,FL_ALIGN_LEFT|FL_ALIGN_CLIP);
		fl_push_clip(x()+Keys,y(),right-x()-Keys,Ruler);
		for (int i = 0; i < m_Grid->w(); i += Tick())
		{
			if (first + i < x() + Keys - 48 || first + i >= right)
				continue;

			char label[32];
			snprintf(label,sizeof label,"%.3g s",double(i)/state.map.pixels);
			fl_draw(label,first+i+3,y()+14);
			fl_yxline(first+i,y()+14,y()+Ruler);
		}

		if (state.update)
		{
			int cx=first+int(state.time*state.map.pixels);
			fl_polygon(cx-4,y()+Ruler-8,cx+4,y()+Ruler-8,cx,y()+Ruler);
		}
		fl_pop_clip();
		bool down[132]={};

		if (state.update)
			for (size_t i = 0; i < state.map.notes.size(); ++i)
			{
				const PatternSource::Note &n = state.map.notes[i];
				if (n.key >= 0 && n.key < 132 && n.start <= state.time && state.time < n.start + n.length)
					down[n.key] = true;
			}
		fl_push_clip(x(),y()+Ruler,Keys,bottom-y()-Ruler);
		for (int black=0;black<2;++black)
			for (int row = 0; row < 132; ++row)
			{
				const int key=Flip(row);
				if (Black(key) != (black == 1))
					continue;

				int from=top+row*rh, to=from+rh;
				if (!black)
				{
					if (key < 131 && Black(key + 1))
						from -= rh / 2;
					if (key > 0 && Black(key - 1))
						to += rh - rh / 2;
				}

				if (to <= y() + Ruler || from >= bottom)
					continue;

				DrawKey(key,from,black ? from+rh : to,down[key]);
			}
		fl_pop_clip();
		fl_pop_clip();
	}

	bool Sync() {
		if (Fl::pushed() && contains(Fl::pushed()))
			return false;

		float last=state.time;
		if (!m_Seq.Read(state))
		{
			if (state.update && int(state.time*state.map.pixels)!=int(last*state.map.pixels))
				redraw();
			return false;
		}

		const PatternSource::Pattern &p = state.map;
		m_Grid->RemoveAllEvents();
		m_Grid->SetGridSizeY(RowHeight());
		m_Grid->SetGridSizeX(p.gridX);
		m_Grid->SetZoomLevel(100.f/p.pixels);
		m_Grid->size(std::max(1000,int(state.length*p.pixels)),132*RowHeight());
		for (size_t i = 0; i < p.notes.size(); ++i)
		{
			const PatternSource::Note &note = p.notes[i];
			m_Grid->AddEventTime(note.start,Flip(note.key),note.length,Fl_SEvent::MELODY,false);
		}
		if (m_Centered != state.pattern)
		{
			int lo=131,hi=0;
			for (size_t i = 0; i < p.notes.size(); ++i)
			{
				const PatternSource::Note &note = p.notes[i];
				lo=std::min(lo,note.key);
				hi=std::max(hi,note.key);
			}

			int mid=p.notes.empty() ? 60 : (lo+hi)/2;
			int visible=m_Scroll->h()-Fl::scrollbar_size();
			int top=Flip(mid)*RowHeight()-visible/2;
			m_Scroll->scroll_to(0,std::max(0,std::min(top,m_Grid->h()-visible)));
			m_Centered=state.pattern;
		}
		redraw();
		return true;
	}
};
