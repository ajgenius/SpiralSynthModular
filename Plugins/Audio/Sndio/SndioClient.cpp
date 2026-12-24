// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"
#include "SndioClient.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <iostream>
using namespace Spiral::Core;

SndioClient::SndioClient() :
	m_Handle(NULL), m_Channels(2), m_Frames(512), m_Samplerate(44100),
	m_Input(false), m_Output(false), m_Written(0), m_Read(0),
	m_Position(0), m_MovedAt(0), m_Latency(0)
{
}

SndioClient::~SndioClient()
{
	Detach();
}

void SndioClient::Detach()
{
	if (m_Handle)
		sio_close(m_Handle);

	m_Handle = NULL;
	m_Timing.Valid = false;
}

bool SndioClient::Attach(const std::string &device, const AudioClientOptions &opt)
{
	Detach();
	if ((!opt.InChannels && !opt.OutChannels) ||
		(opt.InChannels && opt.OutChannels && opt.InChannels != opt.OutChannels)) return false;

	const std::string name = device.empty() || device == "/dev/dsp" ? "default" : device;
	m_Input = opt.InChannels != 0;
	m_Output = opt.OutChannels != 0;
	m_Channels = m_Output ? opt.OutChannels : opt.InChannels;
	m_Written = m_Read = m_Position = 0;
	m_MovedAt = 0;
	m_InputClock.Reset();
	m_OutputClock.Reset();

	m_Handle = sio_open(name.c_str(), (m_Output ? SIO_PLAY : 0) | (m_Input ? SIO_REC : 0), 0);
	if (!m_Handle)
	{
		std::cerr << "sndio: can't open " << name << std::endl;
		return false;
	}

	struct sio_par par;
	sio_initpar(&par);
	par.bits = 16;
	par.sig = 1;
	par.le = SIO_LE_NATIVE;
	par.pchan = par.rchan = m_Channels;
	par.rate = opt.Samplerate;
	par.round = opt.BufferSize;
	par.appbufsz = opt.BufferSize * 3;
	if (!sio_setpar(m_Handle, &par) || !sio_getpar(m_Handle, &par) ||
		par.bits != 16 || par.bps != 2 || !par.sig || par.le != SIO_LE_NATIVE || !par.rate || !par.round ||
		(m_Output && par.pchan != unsigned(m_Channels)) || (m_Input && par.rchan != unsigned(m_Channels)))
	{
		std::cerr << "sndio: " << name << " did not accept settings" << std::endl;
		Detach();
		return false;
	}

	m_Samplerate = par.rate;
	m_Frames = par.round;
	m_Latency = double(par.bufsz) / par.rate;
	m_Descriptors.resize(sio_nfds(m_Handle));
	m_Conv.assign(m_Frames * m_Channels, 0);
	sio_onmove(m_Handle, Moved, this);
	if (!sio_start(m_Handle))
	{
		std::cerr << "sndio: can't start " << name << std::endl;
		Detach();
		return false;
	}

	return true;
}

void SndioClient::Moved(void *context, int frames)
{
	SndioClient *client = static_cast<SndioClient *>(context);
	client->m_Position += frames;
	client->m_MovedAt = AudioMonotonicTime();
}

int SndioClient::WaitForCycle(unsigned milliseconds)
{
	// Each recorded block makes room for a played one, but nothing can say so until it is read.
	const int wanted = m_Input ? POLLIN : POLLOUT;
	const double limit = AudioMonotonicTime() + std::min(milliseconds, 10U) / 1000.0;
	int ready = 0;

	// The server's own messages wake the poll as well, so go on until there is a block.
	for (double left = limit - AudioMonotonicTime(); !(ready & wanted); left = limit - AudioMonotonicTime())
	{
		if (left <= 0)
			return 0;

		const bool starting = m_Output && (m_Input ? !m_Read : !m_MovedAt);
		const int count = sio_pollfd(m_Handle, &m_Descriptors[0], starting ? wanted | POLLOUT : wanted);
		if (poll(&m_Descriptors[0], count, int(std::ceil(left * 1000))) < 0)
			return errno == EINTR ? 0 : -1;

		ready = sio_revents(m_Handle, &m_Descriptors[0]);
		if (ready & POLLHUP)
			return -1;

		// Nobody knows when playback will be heard until it is, so start with silence.
		if (starting && !(ready & POLLIN))
		{
			if (ready & POLLOUT)
			{
				std::fill(m_Conv.begin(), m_Conv.end(), 0);
				if (!WriteConv(m_Frames)) return -1;
			}

			ready = 0;
		}

	}

	const double now = AudioMonotonicTime();
	const double moved = m_MovedAt > 0 ? m_MovedAt : now - double(m_Frames) / m_Samplerate;
	m_Timing.Frame = m_Output ? m_Written : m_Read;
	m_Timing.Frames = m_Frames;
	m_Timing.SampleRate = m_Samplerate;
	m_Timing.CallbackTime = now;
	// After an underrun the device waits for the next block.
	m_Timing.OutputTime = std::max(now, moved + double(m_Written - m_Position) / m_Samplerate);
	m_Timing.InputTime = moved - double(m_Position - m_Read) / m_Samplerate;
	if (m_Input) m_Timing.Step = m_InputClock.Observe(m_Timing.InputTime, m_Frames, m_Samplerate);

	if (m_Output) m_Timing.Step = m_OutputClock.Observe(m_Timing.OutputTime, m_Frames, m_Samplerate);

	m_Timing.Valid = true;
	m_Timing.Estimated = true;
	return 1;
}

bool SndioClient::Write(const float *interleaved, unsigned int frames)
{
	const unsigned samples = frames * m_Channels;
	if (!m_Handle || !m_Output || !interleaved || samples > m_Conv.size()) return false;

	for (unsigned n = 0; n < samples; ++n)
		m_Conv[n] = (short)lrintf(std::max(-1.f, std::min(1.f, interleaved[n])) * SHRT_MAX);

	return WriteConv(frames);
}

bool SndioClient::WriteConv(unsigned frames)
{
	const size_t bytes = frames * m_Channels * sizeof(short);
	if (sio_write(m_Handle, &m_Conv[0], bytes) != bytes) return false;

	m_Written += frames;
	return true;
}

bool SndioClient::Read(float *interleaved, unsigned int frames)
{
	const unsigned samples = frames * m_Channels;
	if (!m_Handle || !m_Input || !interleaved || samples > m_Conv.size()) return false;

	char *data = reinterpret_cast<char *>(&m_Conv[0]);
	for (size_t left = samples * sizeof(short); left;)
	{
		const size_t bytes = sio_read(m_Handle, data, left);
		if (!bytes) return false;

		data += bytes;
		left -= bytes;
	}

	m_Read += frames;
	for (unsigned n = 0; n < samples; ++n) interleaved[n] = m_Conv[n] / float(SHRT_MAX);

	return true;
}
