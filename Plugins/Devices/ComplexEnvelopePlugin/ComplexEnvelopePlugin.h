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
#ifndef COMPLEX_ENVELOPE_PLUGIN_H
#define COMPLEX_ENVELOPE_PLUGIN_H

#include "ClassicEnvelope.h"
#include <atomic>
#include <mutex>
#include "Device.h"
#include "BreakpointCurve.h"
#include <vector>

class ComplexEnvelopePlugin: public Spiral::Core::Device, public Spiral::Core::ClassicEnvelope, public LiveAudioFormat
{
public:
	static const unsigned MaxPoints = 16;
	static const int CurveSections = 10;

	ComplexEnvelopePlugin();
	virtual ~ComplexEnvelopePlugin();

	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();
	virtual void ChangeAudioFormat();
	virtual void Describe(Spiral::Core::Description &d);
	virtual void Apply(Spiral::Core::Description::Reader &r);

	bool UsesClassicCurve() const override { return m_Classic; }
	float Playhead() const override
	{
		return m_ClassicHead.load(std::memory_order_relaxed);
	}

	Spiral::Core::EnvelopeShape ReadShape() override;
	void Edit(const Spiral::Core::EnvelopeShape &shape) override;

protected:
	void ReadClassic(Spiral::Core::Description::Reader &r);
	void DescribeClassic(Spiral::Core::Description &d);
	void ExecuteClassic();

	bool m_Classic = false;
	bool m_Changed = false;
	size_t m_Segment = 1;
	std::atomic<float> m_ClassicHead{-1.0f};
	std::mutex m_Exchange;
	Spiral::Core::EnvelopeShape m_Shape, m_Pending;

	unsigned LiveCount() const;
	void Reserve();
	void BuildEnvelope();

	unsigned long m_Changes;

	Spiral::Core::SignedProperty m_Count;
	Spiral::Core::FloatProperty m_Length;
	Spiral::Core::SignedProperty m_Mode;
	Spiral::Core::FloatProperty m_PointX[MaxPoints], m_PointY[MaxPoints];
	Spiral::Core::FloatProperty m_TangentX[MaxPoints], m_TangentY[MaxPoints];
	Spiral::Core::FloatProperty m_Playhead;

	std::vector<float> m_Envelope;
	size_t m_EnvelopeLength;
	std::vector<Spiral::CurvePoint> m_Points;
	std::vector<Spiral::CurvePoint> m_Tangents;
	std::vector<Spiral::CurvePoint> m_Curve;
	int m_ReservedRate;
	bool m_Stale;

	long m_Position;
	bool m_Triggered;
};

#endif
