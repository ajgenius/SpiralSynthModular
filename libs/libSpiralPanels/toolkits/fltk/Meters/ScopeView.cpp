// SPDX-License-Identifier: GPL-2.0-or-later
/*  SpiralPlugin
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
#include "ScopeView.h"
#include <FL/fl_draw.H>

namespace Spiral
{
	namespace Panels
	{
		ScopeView::ScopeView(int x, int y, int w, int h, const FltkLook &look):
			Fl_Widget(x, y, w, h),
			m_Look(look),
			m_Attenuation(0),
			m_TimeBase(1)
		{
			look.Apply(this);
		}

		void ScopeView::SetSamples(const std::vector<float> &samples)
		{
			if (samples == m_Samples)
				return;

			m_Samples = samples;
			redraw();
		}

		void ScopeView::SetAttenuation(double attenuation)
		{
			if (attenuation == m_Attenuation)
				return;

			m_Attenuation = attenuation;
			redraw();
		}

		void ScopeView::SetTimeBase(double timeBase)
		{
			const double base = timeBase > 0 ? timeBase : 0.001;

			if (base == m_TimeBase)
				return;

			m_TimeBase = base;
			redraw();
		}

		void ScopeView::draw()
		{
			const int middle = h() / 2;
			fl_color(color());
			fl_rectf(x(), y(), w(), h());
			fl_color(m_Look.Colour("marker"));
			fl_line(x(), y() + middle, x() + w(), y() + middle);

			fl_push_clip(x(), y(), w(), h());
			fl_color(m_Look.Colour("trace"));
			const float gain = (float)(1.0 - m_Attenuation);
			const float timeBase = (float)m_TimeBase;
			float previous = 0, next = 0;

			for (int n = 0; n < w(); ++n)
			{
				const size_t p = (size_t)(int)((float)n * timeBase);
				previous = next;
				next = p < m_Samples.size() ? m_Samples[p] * gain * middle : 0.0f;
				fl_line(x() + n - 2, (int)(y() + middle - previous), x() + n - 1, (int)(y() + middle - next));
			}
			fl_pop_clip();
		}
	}
}
