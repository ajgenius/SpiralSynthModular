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

#include <algorithm>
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

		Point(float time = 0, float value = 0) : x(time), y(value) {}
	};

	Point origin;
	bool hasOrigin;
	std::vector<Point> points, lines;
	bool bezier;
	float length;

	EnvelopeShape() : hasOrigin(false), bezier(true), length(2)
	{
		const Point defaults[] = {
			Point(.01f, .07f), Point(.06f, .96f), Point(.13f, .58f), Point(.23f, .34f),
			Point(.42f, .38f), Point(.63f, .43f), Point(.71f, .05f), Point(.97f, 0)
		};
		points.assign(defaults, defaults + sizeof(defaults) / sizeof(defaults[0]));
	}

	void Swap(EnvelopeShape &other)
	{
		std::swap(origin, other.origin);
		std::swap(hasOrigin, other.hasOrigin);
		points.swap(other.points);
		lines.swap(other.lines);
		std::swap(bezier, other.bezier);
		std::swap(length, other.length);
	}

	void Compile()
	{
		lines.clear();
		if (points.empty() || (bezier && points.size() < 4))
			return;

		if (points.front().x > 0)
			lines.push_back(Point(0, bezier ? points.front().y : 0.f));
		lines.push_back(points.front());
		size_t i=0;

		for (; bezier && i + 3 < points.size(); i += 3)
		{
			const Point &a=points[i], &b=points[i+1], &c=points[i+2], &d=points[i+3];
			for (int j = 1; j <= 10; ++j)
			{
				float t=j/10.f,u=1-t;
				lines.push_back(Point(u*u*u*a.x+3*u*u*t*b.x+3*u*t*t*c.x+t*t*t*d.x,
				                 u*u*u*a.y+3*u*u*t*b.y+3*u*t*t*c.y+t*t*t*d.y));
			}
		}

		if (!bezier)
			lines.insert(lines.end(), points.begin() + 1, points.end());
	}
};

class ClassicEnvelope
{
public:
	virtual ~ClassicEnvelope() {}
	virtual bool UsesClassicCurve() const = 0;
	virtual float Playhead() const = 0;
	virtual EnvelopeShape ReadShape() = 0;
	virtual void Edit(const EnvelopeShape &shape) = 0;
};
}
}
