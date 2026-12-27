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


extern "C"
{
	const char *SpiralPlugin_GetHostVersion() { return PACKAGE_VERSION; }
	const char *SpiralPlugin_GetHostABI() { return SSM_HOST_ABI; }
	SpiralPlugin *SpiralPlugin_CreateInstance()
	{
		return new ComplexEnvelopePlugin;
	}

	int SpiralPlugin_GetType() { return SPIRAL_PLUGIN_TYPE_DEVICE; }
	const char **SpiralPlugin_GetIcon() { return SpiralIcon_xpm; }
	int SpiralPlugin_GetID() { return 33; }
	string SpiralPlugin_GetName()
	{
		return "ComplexEnv";
	}

	string SpiralPlugin_GetGroupName() { return "Control"; }
}

///////////////////////////////////////////////////////

#include <cmath>

ComplexEnvelopePlugin::ComplexEnvelopePlugin() :
	m_Changed(false), m_Triggered(false), m_Playhead(-1.f), m_Segment(1)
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

	// Internal: the editor hands over whole shapes, not single values
	m_Position = SignedProperty(Property::ReadOnly | Property::Internal, -1, -1, 0x7FFFFFFF, 1, 1);
	m_Length = FloatProperty(DefaultLinearFlags | Property::Internal, m_Shape.length, 0.0f, 3600.0f, 0.001f, 0.1f);
	m_Bezier = ToggleProperty(Property::WriteOnly | Property::Internal, m_Shape.bezier);
	m_Points = VectorProperty(Property::WriteOnly | Property::Internal);
	RegisterSharedProperty(m_Position, "Position", "Samples played, -1 when stopped");
	RegisterSharedProperty(m_Length, "Length", "Seconds across the envelope");
	RegisterSharedProperty(m_Bezier, "Bezier", "Bezier curves instead of straight lines");
	RegisterSharedProperty(m_Points, "Points", "Points; a Bezier shape starts with its origin");
	PropertiesFromShape(m_Shape);
}

void ComplexEnvelopePlugin::AddPoint(const EnvelopeShape::Point &point)
{
	VectorProperty *pair = new VectorProperty(Property::WriteOnly);
	pair->Add(new FloatProperty(DefaultLinearFlags, point.x, 0.0f, 1.0f, 0.001f, 0.1f));
	pair->Add(new FloatProperty(DefaultLinearFlags, point.y, 0.0f, 1.0f, 0.001f, 0.1f));
	m_Points.Add(pair);
}

void ComplexEnvelopePlugin::PropertiesFromShape(const EnvelopeShape &shape)
{
	SetFloat(m_Length, shape.length);
	SetBoolean(m_Bezier, shape.bezier);
	while (m_Points.size())
		m_Points.RemoveLast();

	if (shape.bezier && (shape.hasOrigin || !shape.points.empty()))
		AddPoint(shape.origin);
	for (size_t n = 0; n < shape.points.size(); ++n)
		AddPoint(shape.points[n]);
}

void ComplexEnvelopePlugin::ExecuteCommands()
{
	SSMCompat::TryLock lock(m_Exchange);
	if (lock.Acquired() && m_Changed)
	{
		m_Shape.Swap(m_Pending);
		m_Changed=false;
		m_Segment=1;
	}
}

void ComplexEnvelopePlugin::Execute()
{
	const std::vector<EnvelopeShape::Point> &lines = m_Shape.lines;
	const float duration=m_Shape.length*m_HostInfo->SAMPLERATE;
	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
	{
		bool trigger=GetInput(0,n)>0;
		if (trigger && !m_Triggered)
		{
			AsSigned(m_Position)=0;
			m_Segment=1;
		}

		m_Triggered=trigger;
		float cv=0;
		if (AsSigned(m_Position) >= duration)
			AsSigned(m_Position) = -1;
		if (AsSigned(m_Position) >= 0)
		{
			float t=AsSigned(m_Position)++/duration;
			while (m_Segment < lines.size() && lines[m_Segment].x <= t)
				++m_Segment;
			if (m_Segment < lines.size())
			{
				const EnvelopeShape::Point &a = lines[m_Segment - 1], &b = lines[m_Segment];
				if (b.x > a.x)
					cv = a.y + (b.y - a.y) * (t - a.x) / (b.x - a.x);
			}
		}

		SetOutput(0,n,cv);
		SetOutput(1,n,GetInput(1,n)*cv);
	}

	m_Playhead.store(AsSigned(m_Position)<0 ? -1.f : AsSigned(m_Position)/duration,SSMCompat::Relaxed);
}

void ComplexEnvelopePlugin::Describe(Description &d)
{
	PropertiesFromShape(ReadShape());
	d.Value(1).Separator(" ").Value(AsSigned(m_Position)).Separator(" ").Value(AsFloat(m_Length))
	 .Separator(" ").Value(AsBoolean(m_Bezier)).Separator(" ").Value(m_Points.size());
	for (unsigned n = 0; n < m_Points.size(); ++n)
	{
		VectorProperty &pair = *(VectorProperty *)m_Points[n];
		d.Line().Value(((FloatProperty *)pair[0])->Value.AsFloat)
		 .Separator(" ").Value(((FloatProperty *)pair[1])->Value.AsFloat);
	}
}

static bool ReadPoint(Description::Reader &r, EnvelopeShape::Point &p)
{
	r.Value(p.x).Value(p.y);
	return !r.Failed() && p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1;
}

void ComplexEnvelopePlugin::Apply(Description::Reader &r)
{
	int version=0, count=0;
	EnvelopeShape shape;
	r.Value(version).Value(AsSigned(m_Position)).Value(shape.length).Value(shape.bezier).Value(count);
	if (r.Failed() || version!=1 || count<0 || size_t(count)!=r.Remaining()/2 ||
	    !isfinite(shape.length) || shape.length<=0 || shape.length>3600)
		return r.Fail();

	if (shape.bezier && count > 0)
	{
		if (!ReadPoint(r, shape.origin))
			return r.Fail();

		shape.hasOrigin=true;
		--count;
	}

	shape.points.resize(count);
	for (size_t i = 0; i < shape.points.size(); ++i)
		if (!ReadPoint(r, shape.points[i]))
			return r.Fail();

	shape.Compile();
	PropertiesFromShape(shape);
	m_Shape.Swap(shape);
	m_Segment=1;
	m_Changed=m_Triggered=false;
}
