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
#pragma once

#include <cstddef>
#include <vector>

namespace Spiral
{
namespace Core
{
struct EnvelopeShape
{
	struct Point
	{
		float x, y;
	};
	Point origin={0,0};
	bool hasOrigin=false;
	std::vector<Point> points = {{.01f,.07f},{.06f,.96f},{.13f,.58f},{.23f,.34f},
	                             {.42f,.38f},{.63f,.43f},{.71f,.05f},{.97f,0}};
	std::vector<Point> lines;
	bool bezier=true;
	float length=2;

	void Compile()
	{
		lines.clear();
		if (points.empty() || (bezier && points.size() < 4))
			return;

		if (points.front().x > 0)
			lines.push_back({0, bezier ? points.front().y : 0.f});
		lines.push_back(points.front());
		size_t i=0;

		for (; bezier && i + 3 < points.size(); i += 3)
		{
			const Point &a=points[i], &b=points[i+1], &c=points[i+2], &d=points[i+3];
			for (int j = 1; j <= 10; ++j)
			{
				float t=j/10.f,u=1-t;
				lines.push_back({u*u*u*a.x+3*u*u*t*b.x+3*u*t*t*c.x+t*t*t*d.x,
				                 u*u*u*a.y+3*u*u*t*b.y+3*u*t*t*c.y+t*t*t*d.y});
			}
		}

		if (!bezier)
			lines.insert(lines.end(), points.begin() + 1, points.end());
	}
};

class ClassicEnvelope
{
public:
	virtual ~ClassicEnvelope() = default;
	virtual bool UsesClassicCurve() const = 0;
	virtual float Playhead() const = 0;
	virtual EnvelopeShape ReadShape() = 0;
	virtual void Edit(const EnvelopeShape &shape) = 0;
};
}
}
