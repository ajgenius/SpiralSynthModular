/*
 * Runtime audio backend facade for OutputPlugin.
 *
 * Device I/O and timestamped transport live in libspiralcore.  This facade keeps Sample mix / volume / HostInfo and
 * picks a compiled-in client from SpiralInfo / HostInfo.AUDIOCLIENT.
 */
#ifndef __OUTPUT_AUDIO_CLIENT_H__
#define __OUTPUT_AUDIO_CLIENT_H__

#include <string>
#include <pthread.h>
#include "SpiralPlugin.h"
#include "Sample.h"
using Spiral::Core::Sample;
#include "AudioStream.h"

class OutputAudioClient
{
public:
	explicit OutputAudioClient(const HostInfo *host);
	~OutputAudioClient();

	bool Configure(const std::string &client, const std::string &destination);
	const std::string &ClientName() const { return m_ClientName; }
	const std::string &Destination() const { return m_Destination; }

	void AllocateBuffer();
	void DeallocateBuffer();
	void SendStereo(const Sample *ldata, const Sample *rdata);
	unsigned GuardTrips() const { return m_GuardTrips.load(SSMCompat::Relaxed); }
	void GetStereo(Sample *ldata, Sample *rdata);
	void SetVolume(float s) { m_Volume = s; }
	void SetNumChannels(int s) { m_Channels = s; }
	float GetVolume() const { return m_Volume; }

	void BeginPeriod(const Spiral::Core::AudioStamp &capture);
	void CommitPeriod(const Spiral::Core::AudioStamp &playback);
	Spiral::Core::AudioStream *Stream() { return &m_Stream; }
	unsigned Underruns() const { return m_Stream.Errors(); }

	bool GetTransport(unsigned long &frame, bool &rolling) const
		{ return m_Client && m_Client->GetTransport(frame, rolling); }
	bool StartTransport() { return m_Client && m_Client->StartTransport(); }
	bool StopTransport() { return m_Client && m_Client->StopTransport(); }
	bool LocateTransport(unsigned long frame) { return m_Client && m_Client->LocateTransport(frame); }
	bool OpenReadWrite();
	bool OpenWrite();
	bool OpenRead();
	bool Close();
	bool JackReady() const;
	void Kill();

	bool IsAttached() const { return m_Client && m_Client->IsAttached(); }

	bool IsCallbackDriven() const { return m_Client && m_Client->IsCallbackDriven(); }

	void SetCallback(void (*run)(void *, unsigned int), void *context)
		{ if (m_Client) m_Client->SetCallback(run, context); }

	unsigned long BufferSize() const { return m_Client ? m_Client->GetBufferSize() : 0; }

	unsigned long SampleRate() const { return m_Client ? m_Client->GetSampleRate() : 0; }


private:
	const HostInfo *host;
	bool Select(const std::string &client);
	bool SelectFallback();
	void DestroyBackend();
	bool OpenMode(unsigned int inChans, unsigned int outChans);
	bool AttachMode(unsigned int inChans, unsigned int outChans);
	Spiral::Core::AudioClientOptions MakeOptions(unsigned int inChans, unsigned int outChans) const;
	Spiral::Core::AudioClient *m_Client;
	std::string m_ClientName;
	std::string m_Destination;
	float m_Volume;
	int m_Channels;
	int m_Frames;
	std::vector<std::string> m_Fallbacks;
	size_t m_Untried;
	bool m_IsDead;
	std::vector<float> m_Out, m_In;
	SSMCompat::Atomic<unsigned> m_GuardTrips;
	unsigned m_Quiet;
	void GuardPlayback();
	Spiral::Core::AudioStream m_Stream;

};

#define OUTPUTCLIENT OutputAudioClient

#endif
