// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_AUDIO_TIMELINE_H
#define SPIRALCORE_AUDIO_TIMELINE_H
#include "AudioStream.h"
#include "PresentationClock.h"
#include "SessionClock.h"
#include <vector>

namespace Spiral
{
namespace Core
{
// One timeline per engine. The host excludes graph/control edits while calling
// these methods; native callbacks own only their AudioStream queue ends.
// Register/unregister before starting or destroying streams. No host/GUI types
// cross this boundary, so both SSM engines use the same scheduling policy.
class AudioTimeline
{
public:
	AudioTimeline();
	void Register(AudioStream *stream);
	void Unregister(AudioStream *stream);
	void Reset();
	bool HasStreamClock() const
	{
		return m_Master != NULL;
	}

	const AtomicClock &Clock() const { return m_Session; }

	bool Prepare(unsigned frames, double rate, double now, AudioStream *preferred = NULL);

	// When to try again after Prepare has returned false, in Clock's time.
	double WakeTime() const { return m_Wake; }
	void Begin();
	void Commit(unsigned frames);
	const AudioStamp &PlaybackStamp() const { return m_PlaybackStamp; }
	const AudioStamp &CaptureStamp() const { return m_CaptureStamp; }
	unsigned long Frame() const { return m_Frame; }
	bool Rolling() const { return m_Rolling; }
	void FollowExternalTransport(bool follow)
	{
		m_ExternalTransport = follow;
	}

	void Start();
	void Stop();
	void Locate(unsigned long frame);

private:
	bool Playing(double &delay) const;
	AudioClient *TransportClient(unsigned long &frame, bool &rolling) const;
	bool m_ExternalTransport;
	std::vector<AudioStream *> m_Streams;
	AudioStream *m_Master;
	SessionClock m_Session;
	PresentationClock m_Presentation;
	AudioStamp m_PlaybackStamp, m_CaptureStamp;
	unsigned long m_Frame;
	bool m_Rolling;
	double m_Rate, m_Wake;
	AudioTimeline(const AudioTimeline &);
	AudioTimeline &operator=(const AudioTimeline &);
};
}
}
#endif
