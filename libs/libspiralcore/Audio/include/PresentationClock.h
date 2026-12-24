// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_PRESENTATION_CLOCK_H
#define SPIRALCORE_PRESENTATION_CLOCK_H
#include "AudioTiming.h"
namespace Spiral
{
namespace Core
{
// Engine-owned mapping from monotonically increasing graph frames to physical
// presentation time. Musical locate/pause never rewinds these frame numbers.
class PresentationClock
{
public:
	PresentationClock();
	void Reset();
	bool Prepare(double now, unsigned frames, double rate, double ahead, AudioStamp &stamp);
	void Commit(unsigned frames);
	double Next(double now) const { return m_Ready ? NextTime() : now; }
	double Wait() const { return m_Wait; }

	// Zero until a period has been prepared since the last reset.
	unsigned Generation() const { return m_Ready ? m_Generation : 0; }

private:
	double NextTime() const { return m_Origin + m_Elapsed / m_Rate; }
	bool m_Ready;
	unsigned m_Generation;
	uint64_t m_Frame, m_Elapsed;
	double m_Origin, m_Rate, m_Ahead, m_Wait;
};
}
}
#endif
