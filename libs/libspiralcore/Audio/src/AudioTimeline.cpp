// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioTimeline.h"
#include <algorithm>
#include <cmath>
#include <limits>
using namespace std;
using namespace Spiral::Core;

// Between blocks the engine also serves commands from the editors.
static const double LongestSleep = 0.005;

AudioTimeline::AudioTimeline() : m_ExternalTransport(false), m_Master(NULL), m_Frame(0), m_Rolling(true), m_Rate(0), m_Wake(0) {}

void AudioTimeline::Reset()
{
	m_Presentation.Reset();
}

void AudioTimeline::Register(AudioStream *stream)
{
	if (find(m_Streams.begin(), m_Streams.end(), stream) != m_Streams.end()) return;

	m_Streams.push_back(stream);
}

void AudioTimeline::Unregister(AudioStream *stream)
{
	vector<AudioStream *>::iterator entry = find(m_Streams.begin(), m_Streams.end(), stream);
	if (entry == m_Streams.end()) return;

	m_Streams.erase(entry);
	if (m_Master == stream)
		m_Master = NULL;
}

static unsigned long TransportFrames(unsigned long frame, double from, double to)
{
	if (from <= 0 || to <= 0 || from == to)
		return frame;

	const long double scaled = static_cast<long double>(frame) * to / from + 0.5L;
	const unsigned long limit = std::numeric_limits<unsigned long>::max();
	return scaled >= limit ? limit : static_cast<unsigned long>(scaled);
}

AudioClient *AudioTimeline::TransportClient(unsigned long &frame, bool &rolling) const
{
	if (!m_ExternalTransport)
	{
		AudioClient *client = m_Master ? m_Master->Client() : NULL;
		return client && client->GetTransport(frame, rolling) ? client : NULL;
	}

	for (size_t i = 0; i < m_Streams.size(); ++i)
	{
		AudioClient *client = m_Streams[i]->Client();
		if (!client || !client->IsAttached() || m_Streams[i]->Failed())
			continue;

		if (client->GetTransport(frame, rolling))
		{
			frame = TransportFrames(frame, client->GetSampleRate(), m_Rate);
			return client;
		}
	}
	return NULL;
}

bool AudioTimeline::Playing(double &delay) const
{
	const unsigned generation = m_Presentation.Generation();
	if (m_Master && m_Master->OutputDelay(generation, delay))
		return true;

	for (unsigned n = 0; n < m_Streams.size(); ++n)
		if (m_Streams[n]->OutputDelay(generation, delay))
			return true;

	return false;
}

bool AudioTimeline::Prepare(unsigned frames, double rate, double now, AudioStream *preferred)
{
	m_Wake = m_Session.Time(now) + LongestSleep;
	if (!frames || !(rate >= 8000 && rate <= 384000)) return false;

	double playingDelay = 0;
	if (rate != m_Rate)
	{
		// An output that adopts its device's rate keeps playing through the change.
		// When every stream was rebuilt instead, restart on the new rate's samples.
		if (!Playing(playingDelay))
			m_Presentation.Reset();
		m_Rate = rate;
	}

	const double period = double(frames) / rate;
	double nativePeriod = period, inputLatency = 0, lookahead = 0;
	AudioStream *master = NULL;
	AudioCycleTiming masterTiming;
	const AtomicClock *counted = NULL;
	for (unsigned n = 0; n < m_Streams.size(); ++n)
	{
		AudioStream *stream = m_Streams[n];
		AudioClient *client = stream->Client();
		if (!client || !client->IsAttached() || stream->Failed()) continue;

		const double nativeRate = client->GetSampleRate();
		if (nativeRate < 8000 || nativeRate > 384000 || !client->GetBufferSize()) continue;

		nativePeriod = max(nativePeriod, double(client->GetBufferSize()) / nativeRate);
		inputLatency = max(inputLatency, client->GetInputLatency());
		lookahead = max(lookahead, stream->Lookahead());
		AudioCycleTiming timing;
		if (!stream->Timing(timing) || now - timing.CallbackTime >= 0.25) continue;

		if (stream->Clock() != &AtomicClock::Platform() && stream->Clock() != &m_Session)
			counted = stream->Clock();

		if (!master || (masterTiming.Estimated && !timing.Estimated) ||
			(masterTiming.Estimated == timing.Estimated && stream == preferred))
		{
			master = stream;
			masterTiming = timing;
		}

	}

	m_Master = master;
	m_Session.Follow(counted, now, m_Presentation.Next(m_Session.Time(now)));
	for (unsigned n = 0; n < m_Streams.size(); ++n)
		m_Streams[n]->SetTimebase(m_Session.Timebase(*m_Streams[n]->Clock()));

	// A stream that joins lines up with those already playing. Only a new
	// generation takes its reference from the master's current route.
	const unsigned generation = m_Presentation.Generation();
	const double masterRoute = max(0.0, masterTiming.RouteLatency);
	bool joining = Playing(playingDelay);
	double masterLatency = joining ? playingDelay : masterRoute;

	double outputLatency = 0;
	for (unsigned n = 0; n < m_Streams.size(); ++n)
	{
		AudioStream *stream = m_Streams[n];
		AudioClient *client = stream->Client();
		if (!client || !client->IsAttached() || stream->Failed()) continue;
		if (client->GetSampleRate() < 8000 || client->GetSampleRate() > 384000 || !client->GetBufferSize())
			continue;

		outputLatency = max(outputLatency, stream->OutputLead(generation, masterLatency));
	}

	const double ahead = max(0.005, outputLatency + 2 * nativePeriod + 2 * period + lookahead);
	if (!m_Presentation.Prepare(m_Session.Time(now), frames, rate, ahead, m_PlaybackStamp))
	{
		m_Wake = m_Session.Time(now) + min(m_Presentation.Wait(), LongestSleep);
		return false;
	}

	if (m_PlaybackStamp.Generation != generation)
	{
		joining = false;
		masterLatency = masterRoute;
	}

	m_CaptureStamp = m_PlaybackStamp;
	m_CaptureStamp.Time -= std::ceil((ahead + inputLatency + 2 * nativePeriod + lookahead) * rate) / rate;
	for (unsigned n = 0; n < m_Streams.size(); ++n)
		m_Streams[n]->SetGeneration(m_PlaybackStamp.Generation, m_PlaybackStamp.Time,
			!joining && m_Streams[n] == m_Master, masterLatency);

	return true;
}

void AudioTimeline::Begin()
{
	unsigned long frame;
	bool rolling;
	if (TransportClient(frame, rolling))
	{
		m_Frame = frame;
		m_Rolling = rolling;
	}
}

void AudioTimeline::Commit(unsigned frames)
{
	m_Presentation.Commit(frames);
	if (m_Rolling)
		m_Frame += frames;
}

void AudioTimeline::Start()
{
	unsigned long position;
	bool rolling;
	AudioClient *client =
		m_ExternalTransport ? TransportClient(position, rolling) : (m_Master ? m_Master->Client() : NULL);
	if (!client || !client->StartTransport())
		m_Rolling = true;
}

void AudioTimeline::Stop()
{
	unsigned long position;
	bool rolling;
	AudioClient *client =
		m_ExternalTransport ? TransportClient(position, rolling) : (m_Master ? m_Master->Client() : NULL);
	if (!client || !client->StopTransport())
		m_Rolling = false;
}

void AudioTimeline::Locate(unsigned long frame)
{
	m_Presentation.Reset();
	unsigned long position;
	bool rolling;
	AudioClient *client =
		m_ExternalTransport ? TransportClient(position, rolling) : (m_Master ? m_Master->Client() : NULL);
	if (!client
		|| !client->LocateTransport(
			m_ExternalTransport ? TransportFrames(frame, m_Rate, client->GetSampleRate()) : frame))
		m_Frame = frame;
}

