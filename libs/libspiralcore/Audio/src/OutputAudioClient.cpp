#include "OutputAudioClient.h"
#include "AudioTransportHub.h"

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <cstring>
#include <algorithm>
#include <iostream>
#include <sys/time.h>

#include "AudioBackend.h"
#include "RoutedAudioClient.h"
#include "SignalGuard.h"

using namespace std;
using namespace Spiral::Core;

OutputAudioClient::OutputAudioClient(const HostInfo *info) :
	host(info),
	m_Client(NULL),
	m_ClientName(""),
	m_Destination("default"),
	m_Volume(0.5f),
	m_Channels(2),
	m_Frames(0),
	m_Untried(0),
	m_IsDead(false),
	m_GuardTrips(0),
	m_Quiet(0)
{

}

OutputAudioClient::~OutputAudioClient()
{
	Close();
	DestroyBackend();
}

void OutputAudioClient::DestroyBackend()
{
	DeallocateBuffer();
	if (m_Client) AudioBackendRegistry::Get()->Destroy(m_ClientName, m_Client);
	m_Client = NULL;
	m_ClientName.clear();
}

bool OutputAudioClient::Select(const string &client)
{
	DestroyBackend();
	m_Client = AudioBackendRegistry::Get()->Create(client);
	if (m_Client) m_ClientName = client;
	return m_Client != NULL;
}

// List the drivers that can stand in for a missing one. Modules load in whatever order
// the disk returns them, so the build's own choice goes first. The dummy would hide the
// failure of the others, so it is only used when there are none.
bool OutputAudioClient::SelectFallback()
{
	// Registry order is the build's preference. JACK is an external
	// stack: chosen by name, never as a fallback.
	const vector<string> names = AudioBackendRegistry::Get()->Names();
	for (vector<string>::const_iterator i = names.begin(); i != names.end(); ++i)
		if (*i != "jack" && (*i != "dummy" || m_Fallbacks.empty()))
			m_Fallbacks.push_back(*i);

	if (m_Fallbacks.empty())
	return false;

#ifdef DEFAULT_OUTPUT_AUDIO_CLIENT
	const vector<string>::iterator preferred = find(m_Fallbacks.begin(), m_Fallbacks.end(), DEFAULT_OUTPUT_AUDIO_CLIENT);
	if (preferred != m_Fallbacks.end())
		rotate(m_Fallbacks.begin(), preferred, preferred + 1);
#endif

	m_Untried = m_Fallbacks.size() - 1;
	Select(m_Fallbacks.front());
	return true;
}

bool OutputAudioClient::Configure(const string &client, const string &destination)
{
	Close();
	m_Fallbacks.clear();
	string requested = client;

	if (requested.empty())
	{
#ifdef DEFAULT_OUTPUT_AUDIO_CLIENT
		requested = DEFAULT_OUTPUT_AUDIO_CLIENT;
#endif
	}

	if (!Select(requested))
	{
		if (!requested.empty())
			cerr << "OutputPlugin: audio client '" << requested
			     << "' is not available; selecting a fallback" << endl;
		const bool explicitDriver = host && !requested.empty() && requested != host->AUDIOCLIENT;

		if (!(explicitDriver ? Select("dummy") : SelectFallback()))
		{
			cerr << "OutputPlugin: no audio output backend was configured at build time" << endl;
			return false;
		}
	}

	m_Destination = destination.empty() ? "default" : destination;
	m_IsDead = false;
	if (m_Fallbacks.empty())
	cerr << "OutputPlugin: using " << m_ClientName
	     << " backend, destination=" << m_Destination << endl;
	return true;
}

AudioClientOptions OutputAudioClient::MakeOptions(unsigned int inChans, unsigned int outChans) const
{
	AudioClientOptions opt;
	if (host)
	{
		opt.BufferSize = (unsigned int)host->BUFSIZE;
		opt.NumBuffers = host->FRAGCOUNT;
		opt.FragSize = (unsigned int)host->FRAGSIZE;
		opt.Samplerate = (unsigned int)host->SAMPLERATE;
	}
	opt.InChannels = inChans;
	opt.OutChannels = outChans;
	opt.Clock = &AudioTransportHub::Get()->Clock();
	return opt;
}

void OutputAudioClient::AllocateBuffer()
{
	if (!host || host->BUFSIZE <= 0) return;

	m_Frames = host->BUFSIZE;
	m_Out.assign(m_Frames * m_Channels, 0);
	m_In.assign(m_Frames * m_Channels, 0);
}

void OutputAudioClient::DeallocateBuffer()
{
	m_Out.clear();
	m_In.clear();
	m_Frames = 0;
}

void OutputAudioClient::SendStereo(const Sample *ldata, const Sample *rdata)
{
	if (m_Channels != 2 || !host || m_Frames != host->BUFSIZE || m_Out.empty() || m_IsDead) return;

	int on = 0;
	for (int n = 0; n < host->BUFSIZE; ++n)
	{
		if (m_IsDead) return;
		float l = ldata ? (*ldata)[n] * m_Volume : 0.f;
		float r = rdata ? (*rdata)[n] * m_Volume : 0.f;

		m_Out[on++] += l;
		m_Out[on++] += r;
	}
}

void OutputAudioClient::GetStereo(Sample *ldata, Sample *rdata)
{
	if (m_Channels != 2 || !host || m_Frames != host->BUFSIZE || m_In.empty() || m_IsDead) return;

	int on = 0;
	for (int n = 0; n < host->BUFSIZE; ++n)
	{
		if (m_IsDead) return;
		if (ldata) ldata->Set(n, m_In[on] * m_Volume);
		on++;
		if (rdata) rdata->Set(n, m_In[on] * m_Volume);
		on++;
	}
}

void OutputAudioClient::BeginPeriod(const AudioStamp &capture)
{
	if (m_Out.empty()) return;

	std::fill(m_Out.begin(), m_Out.end(), 0);
	std::fill(m_In.begin(), m_In.end(), 0);
	m_Stream.Capture(&m_In[0], m_Frames, capture);
}

void OutputAudioClient::GuardPlayback()
{
	const float ceiling = 100;
	const unsigned quiet = 16;

	if (SignalGuard::Broken(&m_Out[0], (int)m_Out.size(), ceiling))
	{
		m_GuardTrips.fetch_add(1, SSMCompat::Relaxed);
		m_Quiet = quiet;
	}

	if (!m_Quiet)
		return;

	--m_Quiet;
	for (size_t n = 0; n < m_Out.size(); ++n)
		m_Out[n] = m_Quiet ? 0 : m_Out[n] * n / m_Out.size();
}

void OutputAudioClient::CommitPeriod(const AudioStamp &playback)
{
	if (!m_Out.empty() && IsAttached())
	{
		GuardPlayback();
		m_Stream.Playback(&m_Out[0], m_Frames, playback);
	}

}

bool OutputAudioClient::JackReady() const
{
	RoutedAudioClient *jack = dynamic_cast<RoutedAudioClient *>(m_Client);
	return jack && jack->SessionReady();
}

bool OutputAudioClient::AttachMode(unsigned int inChans, unsigned int outChans)
{
	if (!m_Client) return false;
	bool resized = false;
	bool reserved = false;
	if (m_ClientName == "jack")
	{
		RoutedAudioClient *jack = dynamic_cast<RoutedAudioClient *>(m_Client);
		if (jack)
		{
			jack->SetPortGroup(AudioTransportHub::Get(), "", true);
			reserved = jack->WaitingForSession();

			if (reserved && !jack->SessionReady())
				return false;

			if (jack->HasPortGroup() && jack->IsAttached())
			{
				if (!jack->ResizePortGroup(inChans, outChans))
				{
					jack->Start();
					return false;
				}

				resized = true;
			}
		}
	}
	if (!resized && !reserved)
		Close();
	AllocateBuffer();
	if (m_Out.empty())
	{
		Close();
		return false;
	}

	m_IsDead = false;

	// The destination names a device of the driver that was asked for, not of a fallback.
	const string target = m_Fallbacks.empty() ? m_Destination : "default";
	if (!resized
		&& !m_Client->Attach(m_ClientName == "jack" && target == "default" ? "SSM-Output" : target,
		MakeOptions(inChans, outChans))) return false;

	if (!m_Stream.Configure(m_Client, inChans, outChans, m_Frames, host->SAMPLERATE))
	{
		Close();
		return false;
	}

	m_Client->SetCallback(AudioStream::Callback, &m_Stream);
	AudioTransportHub::Get()->RegisterStream(&m_Stream);
	if (!m_Stream.Start()) { Close(); return false; }

	return true;
}

// A driver that was asked for is only ever retried. When it is missing, take the first of
// the others that opens. Opening blocks the engine, so once they have all failed each
// retry tries just one of them.
bool OutputAudioClient::OpenMode(unsigned int inChans, unsigned int outChans)
{
	for (;;)
	{
		if (AttachMode(inChans, outChans))
			break;

		if (m_Fallbacks.size() < 2)
			return false;

		rotate(m_Fallbacks.begin(), m_Fallbacks.begin() + 1, m_Fallbacks.end());
		Select(m_Fallbacks.front());
		if (!m_Untried)
			return false;

		--m_Untried;
	}

	if (!m_Fallbacks.empty())
	{
		m_Untried = m_Fallbacks.size() - 1;
		cerr << "OutputPlugin: using " << m_ClientName << " backend instead" << endl;
	}

	return true;
}

bool OutputAudioClient::OpenWrite()
{
	return OpenMode(0, (unsigned int)m_Channels);
}

bool OutputAudioClient::OpenRead()
{
	return OpenMode((unsigned int)m_Channels, 0);
}

bool OutputAudioClient::OpenReadWrite()
{
	return OpenMode((unsigned int)m_Channels, (unsigned int)m_Channels);
}

bool OutputAudioClient::Close()
{
	AudioTransportHub::Get()->UnregisterStream(&m_Stream);
	m_Stream.Stop();
	if (m_Client) m_Client->Detach();

	return true;
}

void OutputAudioClient::Kill()
{
	m_IsDead = true;
	Close();
}
