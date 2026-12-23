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
#include "ClassicEnvelope.h"
#include "Device.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

class ComplexEnvelopePlugin : public Spiral::Core::Device, public Spiral::Core::ClassicEnvelope
{
public:
	ComplexEnvelopePlugin();
	void Execute() override;
	void ExecuteCommands() override;
	void Describe(Spiral::Core::Description &d) override;
	void Apply(Spiral::Core::Description::Reader &r) override;

	bool UsesClassicCurve() const override { return true; }

	float Playhead() const override
	{
		return m_Playhead.load(std::memory_order_relaxed);
	}

	Spiral::Core::EnvelopeShape ReadShape() override {
		std::lock_guard<std::mutex> lock(m_Exchange);
		return m_Changed ? m_Pending : m_Shape;
	}

	void Edit(const Spiral::Core::EnvelopeShape &shape) override {
		std::lock_guard<std::mutex> lock(m_Exchange);
		m_Pending=shape;
		m_Changed=true;
	}
private:
	std::mutex m_Exchange;
	Spiral::Core::EnvelopeShape m_Shape, m_Pending;
	bool m_Changed=false, m_Triggered=false;
	std::atomic<float> m_Playhead{-1.f};
	int m_Position=-1;
	size_t m_Segment=1;
};
