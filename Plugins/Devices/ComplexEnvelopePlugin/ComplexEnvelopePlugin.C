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
#include "SpiralIcon.xpm"
#include <config.h>

using namespace std;
using namespace Spiral::Core;


extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new ComplexEnvelopePlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

#include <cmath>

ComplexEnvelopePlugin::ComplexEnvelopePlugin()
{
	SetUnsigned(DeviceVersion,1);
	m_PluginInfo.Name="ComplexEnv";
	m_PluginInfo.Width=432;
	m_PluginInfo.Height=266;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Trigger CV");
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("CV");
	m_PluginInfo.PortTips.push_back("Output");
	m_Shape.Compile();
}

void ComplexEnvelopePlugin::ExecuteCommands()
{
	std::unique_lock<std::mutex> lock(m_Exchange,std::try_to_lock);

	if (lock && m_Changed)
	{
		swap(m_Shape,m_Pending);
		m_Changed=false;
		m_Segment=1;
	}
}

void ComplexEnvelopePlugin::Execute()
{
	const auto &lines = m_Shape.lines;
	const float duration=m_Shape.length*m_HostInfo->SAMPLERATE;
	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
	{
		bool trigger=GetInput(0,n)>0;
		if (trigger && !m_Triggered)
		{
			m_Position=0;
			m_Segment=1;
		}

		m_Triggered=trigger;
		float cv=0;
		if (m_Position >= duration)
			m_Position = -1;
		if (m_Position >= 0)
		{
			float t=m_Position++/duration;
			while (m_Segment < lines.size() && lines[m_Segment].x <= t)
				++m_Segment;
			if (m_Segment < lines.size())
			{
				const auto &a = lines[m_Segment - 1], &b = lines[m_Segment];
				if (b.x > a.x)
					cv = a.y + (b.y - a.y) * (t - a.x) / (b.x - a.x);
			}
		}

		SetOutput(0,n,cv);
		SetOutput(1,n,GetInput(1,n)*cv);
	}

	m_Playhead.store(m_Position<0 ? -1.f : m_Position/duration,std::memory_order_relaxed);
}

void ComplexEnvelopePlugin::Describe(Description &d)
{
	const EnvelopeShape shape = ReadShape();
	d.Value(1);
	d.Value(m_Position).Key("POSITION", "SignedProperty");
	d.Value(shape.length).Key("LENGTH", "FloatProperty");
	d.Value(shape.bezier).Key("BEZIER", "ToggleProperty");
	if (shape.hasOrigin)
	{
		d.Value(shape.origin.x).Key("ORIGINX", "FloatProperty");
		d.Value(shape.origin.y).Key("ORIGINY", "FloatProperty");
	}

	d.Value(shape.points.size()).Key("COUNT", "UnsignedProperty");
	d.Shaped("POINTS", "VectorProperty", "");
	for (size_t i = 0; i < shape.points.size(); ++i)
	{
		const string row = "POINTS[" + to_string(i) + "]";
		d.Shaped(row, "VectorProperty", "");
		d.Value(shape.points[i].x).Key(row + "[0]", "FloatProperty");
		d.Value(shape.points[i].y).Key(row + "[1]", "FloatProperty");
	}
}

void ComplexEnvelopePlugin::Apply(Description::Reader &r)
{
	int version = 0;
	r.Value(version);
	if (version != 1)
		return r.Fail();

	EnvelopeShape shape;
	int position = -1;
	int count = 0;

	if (r.Named())
{
	int bezier =0;
		if (!r.At(r.Find("POSITION"), position) || !r.At(r.Find("LENGTH"), shape.length)
			|| !r.At(r.Find("BEZIER"), bezier) || !r.At(r.Find("COUNT"), count))
			return r.Fail();

		shape.bezier = bezier !=0;
		shape.hasOrigin = r.Find("ORIGINX") >= 0 || r.Find("ORIGINY") >= 0;
		if (shape.hasOrigin && (!r.At(r.Find("ORIGINX"), shape.origin.x) ||
			!r.At(r.Find("ORIGINY"), shape.origin.y)))
			return r.Fail();
	}
	else
	{
		r.Value(position).Value(shape.length).Value(shape.bezier).Value(count);
	if (shape.bezier && count > 0)
		{
			r.Value(shape.origin.x).Value(shape.origin.y);
			shape.hasOrigin = true;
			--count;
		}
	}

	auto valid = [](const EnvelopeShape::Point &p) {
		return p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1;
	};
	if (r.Failed() || count<0 || (size_t)count > r.Remaining()/2 ||
		(!r.Named() && (size_t)count * 2 != r.Remaining()) ||
		!(shape.length> 0 && shape.length <= 3600) || !valid(shape.origin))
		return r.Fail();

	shape.points.resize(count);
	for (int i = 0; i < count; ++i)
	{
		auto &p = shape.points[i];
		if (r.Named())
		{
			const string row = "POINTS[" + to_string(i) + "]";
			if (!r.At(r.Find(row + "[0]"), p.x) || !r.At(r.Find(row + "[1]"), p.y))
			return r.Fail();
		}
		else
			r.Value(p.x).Value(p.y);

		if (r.Failed() || !valid(p))
			return r.Fail();
	}

	shape.Compile();
	m_Shape = std::move(shape);
	m_Position = position;
	m_Segment = 1;
	m_Changed = m_Triggered = false;
}
