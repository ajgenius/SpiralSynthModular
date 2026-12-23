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
m_EndAngle(0),
m_AnchorAngle(0),
m_RangeStart(0),
m_RangeEnd(0),
m_Pos(0),
m_Update(true),
m_StopUpdate(false),
m_WaveSize(1.0f),
m_Rotation(0),
m_Button(0),
m_Snap(false),
m_SnapDegrees(45),
m_LastMarker(-1),
cb_Move(NULL),
cb_Seek(NULL),
m_BGColour (FL_BLACK),
m_WaveColour (FL_GREEN),
m_SelColour (FL_WHITE),
m_IndColour (FL_BLUE),
m_MrkColour (FL_YELLOW)
{
	box(FL_NO_BOX);
	m_MidX=w/2;
	m_MidY=h/2;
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
	UpdateRange();
}

int Fl_Loop::SampleAt(double angle) const
{
	return (int)(angle * m_Length / 360.0);
}

void Fl_Loop::UpdateRange()
{
	m_RangeStart = SampleAt(m_StartAngle);
	m_RangeEnd = SampleAt(m_EndAngle);
	redraw();
}

void Fl_Loop::SelectAll()
{
	m_StartAngle = 0;
	m_EndAngle = 360;
	UpdateRange();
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
	if (Fl_Group::handle(event))
		return 1;

	if (event == FL_PUSH)
		m_Button = Fl::event_button();
	else if (event != FL_DRAG && event != FL_RELEASE)
		return 0;

	const int button = m_Button;
	if (event == FL_RELEASE)
		m_Button = 0;

	const int mx = Fl::event_x() - (m_MidX + x());
	const int my = Fl::event_y() - (m_MidY + y());
	if (!mx && !my)
	{
		if (event == FL_PUSH)
			m_Button = 0;
		return 1;
	}

	double angle = atan2((double)mx, (double)my) * 180 / M_PI;

	if (angle < 0)
		angle += 360;
	if (m_Snap && m_SnapDegrees > 0)
		angle -= (int)angle % m_SnapDegrees;

	if (event == FL_PUSH)
	{
		m_AnchorAngle = angle;
		m_Rotation = 0;
	}

	if (button == 1)
	{
		m_StartAngle = std::min(m_AnchorAngle, angle);
		m_EndAngle = std::max(m_AnchorAngle, angle);
		UpdateRange();
	}
	else if (button == 2 && (event == FL_PUSH || angle != m_AnchorAngle))
	{
		const int sample = SampleAt(angle);

		m_AnchorAngle = angle;
		m_Pos = sample;
		if (cb_Seek)
			cb_Seek(this, sample);
	}
	else if (button == 3)
	{
		double delta = m_AnchorAngle - angle;
		if (delta > 180)
			delta -= 360;
		if (delta < -180)
			delta += 360;

		const double previous = trunc(m_Rotation * m_Length / 360.0);
		m_Rotation += delta;
		m_AnchorAngle = angle;
		const int samples = (int)(trunc(m_Rotation * m_Length / 360.0) - previous);

		if (samples && cb_Move)
			cb_Move(this, samples);
	}
	return 1;
}
