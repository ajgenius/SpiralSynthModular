// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "Plugins/Devices/SeqPlugin/PatternSource.h"
#include "Fl_EventMap.h"
#include <FL/Fl_Scroll.H>
#include <FL/fl_draw.H>
#include <algorithm>

class PatternView: public Fl_Scroll
{
	class Grid: public Fl_EventMap
	{
		PatternView &m_Owner;
	public:
		Grid(int x,int y,PatternView &owner): Fl_EventMap(x,y,1000,1000),m_Owner(owner) {
			SetType(MELODY_MAP);
			const int keys[]={FL_YELLOW,FL_BLUE,FL_YELLOW,FL_BLUE,FL_YELLOW,FL_BLUE,
			                  FL_YELLOW,FL_YELLOW,FL_BLUE,FL_YELLOW,FL_BLUE,FL_YELLOW};
			std::copy(keys,keys+12,GetKeyColMap());
			end();
		}

		void draw() override {
			fl_color(139);
			fl_rectf(x(),y(),w(),h());
			fl_color(140);
			for (int row = 0; row < 132; ++row)
			{
				int line=y()+row*m_Owner.state.map.gridY;
				fl_line(x(),line,x()+w()-1,line);
			}

			for (int i = 0; i < children(); ++i)
				draw_child(*child(i));
			if (m_Owner.state.update)
			{
				int cursor=x()+int(m_Owner.state.time*m_Owner.state.map.pixels);
				fl_color(FL_BLACK);
				fl_line(cursor,y(),cursor,y()+h()-1);
			}
		}
	};
	Grid *m_Grid;
	PatternSource &m_Seq;
	int m_Centered;
	static void Deleted(Fl_Widget *,void *data) {
		Fl_SEvent *note=static_cast<Fl_SEvent *>(data);
		PatternView *view=static_cast<PatternView *>(note->parent()->parent());
		view->m_Seq.Erase(view->state.pattern,note->GetID());
	}

	static void Edited(Fl_Widget *w,void *) {
		Fl_SEvent *note=static_cast<Fl_SEvent *>(w);
		PatternView *view=static_cast<PatternView *>(w->parent()->parent());
		view->m_Seq.Edit(view->state.pattern,note->GetID(),
			PatternSource::Note(note->GetStartTime(),note->GetGroup(),note->GetLengthTime(),int(note->GetType())));
	}
public:
	PatternSource::Snapshot state;
	PatternView(int x,int y,int w,int h,PatternSource &seq): Fl_Scroll(x,y,w,h),m_Seq(seq) {
		m_Grid=new Grid(x,y,*this);
		m_Grid->m_Callbacks.cb_DelEvent=Deleted;
		m_Grid->m_Callbacks.cb_NewEvent=Edited;
		m_Grid->m_Callbacks.cb_MoveEvent=Edited;
		end();
	}

	bool Sync() {
		if (Fl::pushed() && contains(Fl::pushed()))
			return false;

		float last=state.time;
		if (!m_Seq.Read(state))
		{
			if (state.update && int(state.time*state.map.pixels)!=int(last*state.map.pixels))
				m_Grid->redraw();
			return false;
		}

		const PatternSource::Pattern &p = state.map;
		m_Grid->RemoveAllEvents();
		m_Grid->SetGridSizeY(p.gridY);
		m_Grid->SetGridSizeX(p.gridX);
		m_Grid->SetZoomLevel(100.f/p.pixels);
		m_Grid->size(std::max(1000,int(state.length*p.pixels)),132*p.gridY);
		for (size_t i = 0; i < p.notes.size(); ++i)
		{
			const PatternSource::Note &note = p.notes[i];
			m_Grid->AddEventTime(note.start,note.key,note.length,Fl_SEvent::MELODY,false);
		}
		if (m_Centered != state.pattern && !p.notes.empty())
		{
			int lo=131,hi=0;
			for (size_t i = 0; i < p.notes.size(); ++i)
			{
				const PatternSource::Note &note = p.notes[i];
				lo=std::min(lo,note.key);
				hi=std::max(hi,note.key);
			}

			int top=(hi+1)*p.gridY<h()-20 ? 0 : (lo+hi+1)*p.gridY/2-h()/2;
			scroll_to(0,std::max(0,std::min(top,m_Grid->h()-h())));
			m_Centered=state.pattern;
		}
		redraw();
		return true;
	}
};
