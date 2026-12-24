// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_AUDIO_STREAM_H
#define SPIRALCORE_AUDIO_STREAM_H
#include "AudioClient.h"
#include "ThreadCompatibility.h"
#include "TimedAudioBuffer.h"
#include <vector>
#include <pthread.h>

namespace Spiral
{
namespace Core
{
// Borrows a prepared native client. The owner stops callbacks before Configure
// or destruction. Engine and callback own separate scratch and queue ends.
class AudioStream
{
public:
	AudioStream();
	~AudioStream();
	bool Configure(AudioClient *client, unsigned inputs, unsigned outputs,
		unsigned engineFrames, double engineRate);
	bool AdoptNativeOutput(unsigned frames, double rate);
	bool Start();
	void Stop();
	void BeginPatchReplacement();
	void EndPatchReplacement();
	static void Callback(void *context, unsigned frames);
	bool Transfer(unsigned frames);
	bool Playback(const float *samples, unsigned frames, const AudioStamp &stamp);
	void Capture(float *samples, unsigned frames, const AudioStamp &stamp);
	void SetTimebase(const AudioTimebase &timebase);
	void SetGeneration(unsigned value, double firstOutputTime = 0, bool master = false, double masterLatency = 0);
	double OutputLead(unsigned generation, double masterLatency) const;

	// Delay from a stamp's time to the converter, for a stream already playing this generation.
	bool OutputDelay(unsigned generation, double &delay) const;
	bool Timing(AudioCycleTiming &timing);
	AudioClient *Client() const { return m_Client; }
	const AtomicClock *Clock() const { return m_Clock; }
	unsigned Capacity() const { return m_Capacity; }
	unsigned Errors() const { return __sync_fetch_and_add(&m_Errors, 0); }
	bool Failed() const { return __sync_fetch_and_add(&m_Failed, 0) != 0; }
	double Lookahead() const;

private:
	void Clear();
	bool Placed() const { return m_Clock == &AtomicClock::Platform() || m_Timebase.Anchor; }
	AudioStamp Native(const AudioStamp &stamp, double offset = 0) const;
	bool PublishPreparedTiming();
	bool FirstOutputTime(unsigned generation, double &time);
	enum OutputState { Playing, Held, WaitingForGraph, GraphReady };
	int m_OutputState;
	bool Transfer(unsigned frames, double &startTime);
	static void *Worker(void *context);
	pthread_t m_Worker;
	bool m_Running;
	int m_Stop;
	AudioClient *m_Client;
	std::vector<TimedAudioBuffer *> m_Input, m_Output;
	std::vector<float> m_Native, m_NativeMono, m_EngineMono;
	unsigned m_Capacity, m_EngineFrames, m_InvalidTiming, m_NativeEpoch;
	double m_EngineRate, m_NativeRate, m_QueueOffset, m_RouteLead, m_PendingRouteUntil;
	mutable unsigned m_Errors;
	mutable int m_Failed;
	unsigned m_Generation, m_Restarts;
	const AtomicClock *m_Clock;
	AudioTimebase m_Timebase;
	AudioTimingMailbox m_Mailbox;
	bool m_CallbackOutput;
	AudioTimingMailbox m_GraphStarts;
	AudioCycleTiming m_GraphStart;
	AudioCycleTiming m_LastTiming, m_PreviousTiming;
	AudioRateEstimator m_InputRate, m_OutputRate;
	AudioStream(const AudioStream &);
	AudioStream &operator=(const AudioStream &);
};
}
}
#endif
