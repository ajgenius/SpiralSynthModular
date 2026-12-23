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
#include <algorithm>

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
			const double base = timeBase > 0 ? timeBase : 0;

			if (base == m_TimeBase)
				return;

			m_TimeBase = base;
			redraw();
		}

		void ScopeView::draw()
		{
			if (w() <= 0 || h() <= 0)
				return;

			const int middle = h() / 2;
			const int range = std::max(0, middle - 1);
			fl_color(color());
			fl_rectf(x(), y(), w(), h());
			fl_color(m_Look.Colour("marker"));
			fl_line(x(), y() + middle, x() + w() - 1, y() + middle);

			fl_push_clip(x(), y(), w(), h());
			fl_color(m_Look.Colour("trace"));
			const float gain = (float)(1.0 - m_Attenuation);
			const bool fit = m_TimeBase == 0;
			const size_t points = fit ? m_Samples.size() : (size_t)w();
			int previousX = 0, previousY = 0;
			bool joined = false;

			for (size_t n = 0; n < points; ++n)
			{
				const double index = fit ? n : n * m_TimeBase;
				if (index >= m_Samples.size())
					break;

				const float sample = m_Samples[(size_t)index] * gain;
				if (sample != sample || sample > 1e30 || sample < -1e30)
				{
					joined = false;
					continue;
				}

				const int px = fit && points > 1 ? x() + (int)(n * (w() - 1) / (points - 1)) : x() + (int)n;
				const float level = std::max(-1.0f, std::min(1.0f, sample));
				const int py = (int)(y() + middle - level * range);

				if (joined)
					fl_line(previousX, previousY, px, py);

				previousX = px;
				previousY = py;
				joined = true;
			}
			fl_pop_clip();
		}
	}
}
