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

#ifndef AUDIO_TRANSPORT_HUB
#define AUDIO_TRANSPORT_HUB

#include "AudioDriver.h"
#include "OutputAudioClient.h"
#include <vector>
#include <map>
#include "AudioTimeline.h"

struct OutputSession;

class AudioEndpoint : public AudioDriver
{
public:
	AudioEndpoint() : m_Session(NULL), m_Backend("Default"), m_Destination("Default") {}
	const std::string &Backend() const { return m_Backend; }
	const std::string &Destination() const { return m_Destination; }
	void SetRoute(const std::string &backend, const std::string &destination);
	virtual void TransportModeChanged(int mode) {}
	virtual int RequestedTransportMode() const = 0;

	void NotifyBufferAndSampleRate(unsigned long frames, unsigned long rate)
		{ if (ChangeBufferAndSampleRate) ChangeBufferAndSampleRate(frames, rate, m_Parent); }
protected:
	OutputAudioClient *Client() const;
	int SessionMode() const;

private:
	friend class AudioTransportHub;
	OutputSession *m_Session;
	std::string m_Backend, m_Destination;
};

class AudioTransportHub
{
public:
	enum Mode {NO_MODE,INPUT,OUTPUT,DUPLEX,CLOSED};

	static AudioTransportHub *Get();

	void SetHost(const HostInfo *host);
	void SetDestinationDefaults(const std::map<std::string, std::string> &defaults);
	void BeginPatchReplacement();
	void EndPatchReplacement();

	void Attach(AudioEndpoint *endpoint, const HostInfo *host);
	void Detach(AudioEndpoint *endpoint);
	bool IsRepresentative(const AudioEndpoint *endpoint) const;
	OutputAudioClient *Transport() const;
	bool IsCallbackDriven() const;
	Mode GetMode() const;
	unsigned Underruns() const;

	void OpenMode(Mode mode);
	void Close();
	void Reconfigure();
	void UpdateMemberModes(AudioEndpoint *endpoint, bool apply = false);

	void EngineFormat(bool follow, int &frames, int &rate) const;
	void Service();
	static void ServiceConnections();

	void RegisterStream(Spiral::Core::AudioStream *stream);
	void UnregisterStream(Spiral::Core::AudioStream *stream);
	bool HasStreamClock() const { return m_Timeline.HasStreamClock(); }
	const AtomicClock &Clock() const { return m_Timeline.Clock(); }
	bool PreparePeriod();
	bool PreparePeriod(double monotonicNow);
	double WakeTime() const { return m_Host ? m_Timeline.WakeTime() : Clock().Now() + 0.005; }
	bool WaitPeriod();
	void BeginPeriod();
	void CommitPeriod();
	const Spiral::Core::AudioStamp &PlaybackStamp() const { return m_Timeline.PlaybackStamp(); }
	const Spiral::Core::AudioStamp &CaptureStamp() const { return m_Timeline.CaptureStamp(); }

	unsigned long Frame() const { return m_Timeline.Frame(); }
	bool Rolling() const { return m_Timeline.Rolling(); }
	void FollowExternalTransport(bool follow)
	{
		m_Timeline.FollowExternalTransport(follow);
	}

	void Start();
	void Stop();
	void Locate(unsigned long frame);

private:
	AudioTransportHub();
	friend class AudioEndpoint;
	void Bind(AudioEndpoint *endpoint);
	void RebindDefaults();
	void Release(OutputSession *session);
	OutputSession *Preferred(bool allowOverride = true) const;
	std::string ResolvedDestination(const AudioEndpoint &endpoint) const;
	static AudioTransportHub *m_Singleton;
	std::vector<OutputSession *> m_Sessions;
	const HostInfo *m_Host;
	std::string m_DefaultDriver, m_DefaultSetting, m_DefaultDestination;
	std::map<std::string, std::string> m_DestinationDefaults;
	bool m_DefaultsChanged;
	Spiral::Core::AudioTimeline m_Timeline;
};

#endif
