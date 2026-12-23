// SPDX-License-Identifier: GPL-2.0-or-later
#include "PresentationClock.h"
#include <algorithm>
#include <cmath>
using namespace Spiral::Core;

PresentationClock::PresentationClock() : m_Ready(false), m_Generation(1), m_Frame(0), m_Elapsed(0),
	m_Origin(0), m_Rate(0), m_Ahead(0), m_Wait(0)
{
}

void PresentationClock::Reset()
{
	m_Ready = false;
}

bool PresentationClock::Prepare(double now, unsigned frames, double rate, double ahead, AudioStamp &stamp)
{
	if (!frames || rate < 8000 || rate > 384000) return false;

	if (m_Ready && now > NextTime() + 0.05)
		m_Ready = false;

	if (!m_Ready)
	{
		++m_Generation;
		m_Rate = rate;
		m_Ahead = ahead;

		// Start on a whole sample of the timebase. A device counting the same
		// samples can then be addressed without interpolating.
		m_Origin = std::floor((now + ahead) * rate + 1e-6) / rate;
		m_Elapsed = 0;
		m_Ready = true;
		}

	else if (m_Rate != rate)
	{
		m_Origin = NextTime();
		m_Elapsed = 0;
		m_Rate = rate;
	}

	if (std::fabs(ahead - m_Ahead) > 0.5 / rate)
		m_Ahead = ahead;
	m_Wait = std::max(0.0, NextTime() - m_Ahead - now);
	if (m_Wait > 0.00001) return false;

	stamp.Frame = m_Frame;
	stamp.Generation = m_Generation;
	stamp.Time = NextTime();
	stamp.Step = 1 / rate;
	return true;
}

void PresentationClock::Commit(unsigned frames)
{
	m_Frame += frames;
	m_Elapsed += frames;
}
