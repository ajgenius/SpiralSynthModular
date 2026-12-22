/*  LoopWidget
 *  Copyleft (C) 2000 David Griffiths <dave@pawfal.org>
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

#include "Fl_Loop.h"
#include <iostream>
#include <FL/fl_draw.H>
#include <algorithm>
#include <math.h>
#include <string.h>

/////////////////////////////////////////////////////////////////////////////

static const int   REZ   = 1000;
static const float RADCONV = 0.017453292;
static const int   INDW = 3; // indicator width




Fl_Loop::Fl_Loop(int x, int y, int w, int h, const char* label) :
Fl_Group(x,y,w,h,label),
m_MainWin(NULL),
m_Length(0),
m_InnerRad((int)(w/2*0.75f)+1),
m_OuterRad((int)(w/2*0.95f)+1),
m_BorderRad(w/2),
m_StartAngle(0),
m_EndAngle(1),
m_MoveAngle(0.0f),
m_RangeStart(0),
m_RangeEnd(0),
m_Angle(0),
m_Pos(0),
m_Update(true),
m_StopUpdate(false),
m_WaveSize(1.0f),
m_Move(0),
m_LastMove(0),
m_Snap(false),
m_SnapDegrees(45),
m_LastMarker(-1),
cb_Move(NULL),
m_BGColour (FL_BLACK),
m_WaveColour (FL_GREEN),
m_SelColour (FL_WHITE),
m_IndColour (FL_BLUE),
m_MrkColour (FL_YELLOW)
{
	box(FL_NO_BOX);
	m_MidX=w/2;
	m_MidY=w/2;
}

void Fl_Loop::SetData(float const *set, const int Len)
{
	if (set && Len > 0)
		m_data.assign(set, set + Len);
	else
		m_data.clear();

	SetLength(Len);
}

void Fl_Loop::SetLength(const int Len)
{
	m_Length = std::max(0, std::min(Len, (int)m_data.size()));
	m_RangeStart=(long)(m_StartAngle*(m_Length/360.0f));
	while (m_RangeStart < 0) m_RangeStart += m_Length;
	while (m_RangeStart > m_Length) m_RangeStart -= m_Length;

	m_RangeEnd=(long)(m_EndAngle*(m_Length/360.0f));
	while (m_RangeEnd < 0) m_RangeEnd += m_Length;
	while (m_RangeEnd > m_Length) m_RangeEnd -= m_Length;
	redraw();
}

void Fl_Loop::SelectAll()
{
	m_RangeStart=0;
	m_RangeEnd=m_Length;
}

void Fl_Loop::DrawSpoke(float degrees) const
{
	const double dx = sin(degrees * RADCONV), dy = cos(degrees * RADCONV);
	fl_line((int)(m_MidX + x() + dx * m_InnerRad), (int)(m_MidY + y() + dy * m_InnerRad),
	        (int)(m_MidX + x() + dx * m_OuterRad), (int)(m_MidY + y() + dy * m_OuterRad));
}

void Fl_Loop::DrawWav()
{
	const double thickness = (m_OuterRad - m_InnerRad) / 2.0;
	int previousX = 0, previousY = 0;

	for (int i = 0; i <= REZ; ++i)
	{
		const double angle = i * 360.0 / REZ;
		const int index = (int)((i % REZ) * (double)m_Length / REZ);
		const float sample = m_Length ? m_data[index] * m_WaveSize : 0;
		const double radius = m_InnerRad + thickness * (1 + std::max(-1.f, std::min(sample, 1.f)));
		const int px = (int)(m_MidX + x() + sin(angle * RADCONV) * radius);
		const int py = (int)(m_MidY + y() + cos(angle * RADCONV) * radius);

		fl_color(angle > m_StartAngle && angle < m_EndAngle ? m_SelColour : m_WaveColour);
		if (i)
			fl_line(previousX, previousY, px, py);

		previousX = px;
		previousY = py;
	}

	fl_color(m_MrkColour);
	if (m_SnapDegrees > 0)
		for (int angle = 0; angle < 360; angle += m_SnapDegrees)
			DrawSpoke(angle);

	if (m_Update)
	{
		fl_color(m_IndColour);
		fl_line_style(FL_SOLID, INDW);
		DrawSpoke(m_Length ? 360.0 * m_Pos / m_Length : 0);
		fl_line_style(0);
	}
}

void Fl_Loop::DrawPosMarker()
{
	const int marker = m_Length ? (int)(REZ * (double)m_Pos / m_Length) : 0;
	if (m_Update && marker != m_LastMarker)
	{
		m_LastMarker = marker;
		redraw();
	}
}

void Fl_Loop::DrawWidgets()
{
	Fl_Group::draw();
}

void Fl_Loop::DrawEveryThing()
{
	if (damage() & (FL_DAMAGE_EXPOSE|FL_DAMAGE_ALL))
	{
		const int inner = m_InnerRad - 4;
		const int outer = m_OuterRad + 5;

		fl_color (m_BGColour);
		fl_pie(m_MidX+x()-outer, m_MidY+y()-outer, outer*2, outer*2, 0, 360);
		fl_color (color());
		fl_pie(m_MidX+x()-inner, m_MidY+y()-inner, inner*2, inner*2, 0, 360);

		fl_push_clip(x(), y(), w(), h());
		DrawWav();
		fl_pop_clip();
	}

	DrawWidgets();
}

void Fl_Loop::draw()
{	
	DrawEveryThing();
}

int Fl_Loop::handle(int event)
{
	static int LastButtonPushed=0;

	// call base
	if (!Fl_Group::handle(event))
	{
	switch (event) 
	{
  		case FL_PUSH:
			LastButtonPushed=Fl::event_button();
			// fall through
		case FL_DRAG:
    		{				
				int mx = Fl::event_x()-(m_MidX+x());
				int my = Fl::event_y()-(m_MidY+y());
				if (!mx && !my) break;
				    			
				double angle = 90+atan2((float)-my, (float)mx)*180/M_PI;
				while (angle < m_Angle-180) angle += 360;
				while (angle > m_Angle+180) angle -= 360;
				
				while (angle < 0) angle += 360;
				while (angle > 360) angle -= 360;
				
				m_Angle=angle;
				
				// snap
				if (m_Snap && m_SnapDegrees > 0)
				{
					m_Angle-=(int)m_Angle%m_SnapDegrees;
				}
				
				if (LastButtonPushed==2)
				{
					m_Pos=m_Angle*(m_Length/360.0f);
						
					while (m_Pos < 0) m_Pos += m_Length;
					while (m_Pos > m_Length) m_Pos -= m_Length;
				}
				else if (LastButtonPushed==1)			
				{	
					switch (event) 
					{
  						case FL_PUSH:
						{					
							m_StartAngle=m_Angle;
							m_EndAngle=m_Angle;			
							redraw();
						}
						break;
							
						case FL_DRAG:    								
						{
							if (m_Angle>m_StartAngle)
							{
								m_EndAngle=m_Angle;
							}
							else
							{
								m_StartAngle=m_Angle;
							}
							redraw();
						}
						break;
					}
					
					// convert angle to sample data
					m_RangeStart=(long)(m_StartAngle*(m_Length/360.0f));
					while (m_RangeStart < 0) m_RangeStart += m_Length;
					while (m_RangeStart > m_Length) m_RangeStart -= m_Length;
					
					m_RangeEnd=(long)(m_EndAngle*(m_Length/360.0f));
					while (m_RangeEnd < 0) m_RangeEnd += m_Length;
					while (m_RangeEnd > m_Length) m_RangeEnd -= m_Length;
					
				}else if (LastButtonPushed==3)			
				{
				switch (event) 
					{
						case FL_PUSH:
						{
							m_MoveAngle=m_Angle;
							
							// reset the last
							// convert angle to sample data
							m_LastMove=(int)(m_MoveAngle*(m_Length/360.0f));
							while (m_LastMove < 0) m_LastMove += m_Length;
							while (m_LastMove > m_Length)
								m_LastMove -= m_Length;
						}
						break;
						
						case FL_DRAG:    								
						{
							m_MoveAngle=m_Angle;
							redraw();
						}
						break;
					}
					
					// convert angle to sample data
					m_Move=(int)(m_MoveAngle*(m_Length/360.0f));
					while (m_Move < 0) m_Move += m_Length;
					while (m_Move > m_Length) m_Move -= m_Length;
																
					// do the move
					if (cb_Move) cb_Move(this,m_LastMove-m_Move);
					
					m_LastMove=m_Move;
				}
			} 
			break;
		
		case FL_RELEASE:
			break;
		
		default:
			return 0;
  		}
	
	}
	return 1;
}
