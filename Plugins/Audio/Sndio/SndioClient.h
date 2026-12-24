// SPDX-License-Identifier: GPL-2.0-or-later
// Blocking sndio client, the native audio interface of OpenBSD.
#ifndef SPIRALCORE_SNDIO_CLIENT
#define SPIRALCORE_SNDIO_CLIENT

#include <string>
#include <vector>
#include <poll.h>
#include <sndio.h>
#include "AudioClient.h"

namespace Spiral
{
namespace Core
{

class SndioClient : public AudioClient
{
public:
	SndioClient();
	~SndioClient();

	bool Attach(const std::string &device, const AudioClientOptions &opt);
	void Detach();
	bool IsAttached() const { return m_Handle != NULL; }
	unsigned long GetBufferSize() const { return m_Frames; }
	unsigned long GetSampleRate() const { return m_Samplerate; }
	int WaitForCycle(unsigned milliseconds);
	bool GetCycleTiming(AudioCycleTiming &timing) const { timing = m_Timing; return timing.Valid; }
	double GetInputLatency() const { return m_Latency; }
	double GetOutputLatency() const { return m_Latency; }
	bool Write(const float *interleaved, unsigned int nframes);
	bool Read(float *interleaved, unsigned int nframes);

private:
	SndioClient(const SndioClient &);
	SndioClient &operator=(const SndioClient &);

	static void Moved(void *context, int frames);
	bool WriteConv(unsigned frames);

	struct sio_hdl *m_Handle;
	std::vector<struct pollfd> m_Descriptors;
	std::vector<short> m_Conv;
	int m_Channels;
	unsigned m_Frames, m_Samplerate;
	bool m_Input, m_Output;
	int64_t m_Written, m_Read;
	int64_t m_Position; // frames the device has played and recorded
	double m_MovedAt;   // when it said so, or zero until it is heard
	double m_Latency;
	AudioCycleTiming m_Timing;
	AudioTimeSmoother m_InputClock, m_OutputClock;
};

}
}

#endif
