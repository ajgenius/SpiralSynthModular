// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioTiming.h"
#include "AtomicClock.h"
#include <algorithm>
#include <cmath>

namespace Spiral
{
namespace Core
{
double AudioMonotonicTime()
{
	return AtomicClock::Platform().Now();
}

AudioTimingMailbox::AudioTimingMailbox() : m_Back(0), m_Front(1), m_Middle(2) {}

void AudioTimingMailbox::Publish(const AudioCycleTiming &value)
{
	m_Slots[m_Back] = value;
	__sync_synchronize();
	m_Back = __sync_lock_test_and_set(&m_Middle, m_Back | 4) & 3;
	__sync_synchronize();
}

bool AudioTimingMailbox::Read(AudioCycleTiming &value)
{
	if (!(__sync_fetch_and_add(&m_Middle, 0) & 4)) return false;

	m_Front = __sync_lock_test_and_set(&m_Middle, m_Front) & 3;
	__sync_synchronize();
	value = m_Slots[m_Front];
	return true;
}

AudioTimeSmoother::AudioTimeSmoother()
	: m_Ready(false), m_Next(0), m_Pace(0), m_Slew(0), m_Error(0), m_Count(0), m_Elapsed(0)
{
}

double AudioTimeSmoother::Observe(double &time, unsigned frames, double rate)
{
	if (!m_Ready)
	{
		m_Ready = true;
		m_Next = time;
		m_Pace = m_Slew = m_Error = m_Elapsed = 0;
		m_Count = 0;
	}

	m_Error += time - m_Next;
	++m_Count;
	time = m_Next;

	const double step = (1 + m_Pace + m_Slew) / rate;
	m_Next += frames * step;
	m_Elapsed += frames / rate;

	// The steps average out over half a second.
	if (m_Elapsed >= 0.5)
		Correct(m_Elapsed);

	return step;
}

void AudioTimeSmoother::Correct(double period)
{
	const double error = m_Error / m_Count;
	m_Error = m_Elapsed = 0;
	m_Count = 0;

	// After a long stall, start again from the card's next report.
	if (std::fabs(error) > 0.02)
	{
		m_Ready = false;
		return;
	}

	// Too gentle to hear: at most 0.05%, a hundredth of a semitone.
	m_Slew = std::max(-0.0005, std::min(0.0005, error * 0.2 / period));
	m_Pace = std::max(-0.005, std::min(0.005, m_Pace + m_Slew * 0.05));
}

AudioRateEstimator::AudioRateEstimator() { Reset(); }

void AudioRateEstimator::Reset()
{
	m_Ready = false;
	m_Frame = 0;
	m_Time = m_Step = 0;
}

double AudioRateEstimator::Observe(uint64_t frame, double time, double nominalRate)
{
	if (!(nominalRate > 0) || !(time >= 0)) return 0;

	const double nominalStep = 1 / nominalRate;
	if (!m_Ready || frame <= m_Frame || time <= m_Time || time - m_Time > 1)
	{
		m_Step = nominalStep;
	}
	else
	{
		const double observed = (time - m_Time) / double(frame - m_Frame);
		if (std::fabs(observed / nominalStep - 1) < 0.01)
			m_Step += (observed - m_Step) * 0.02;
		else
			m_Step = nominalStep;
	}

	m_Ready = true;
	m_Frame = frame;
	m_Time = time;
	return m_Step;
}
}
}
