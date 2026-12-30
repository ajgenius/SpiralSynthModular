// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_VOICE_POOL_H
#define SPIRAL_VOICE_POOL_H

#include <map>
#include <string>
#include <vector>

#include "SpiralPlugin.h"

class VoiceCopySource
{
public:
	virtual ~VoiceCopySource() {}
	virtual SpiralPlugin *CreateVoiceCopy() const = 0;
};

class VoiceStateKey
{
public:
	virtual ~VoiceStateKey() {}
	virtual void DescribeVoiceKey(Spiral::Core::Description &key) const = 0;
};

class VoiceOutputSource
{
public:
	virtual ~VoiceOutputSource() {}
	virtual Sample *VoiceOutput(unsigned port, unsigned voice) = 0;

	virtual bool SumsVoices(unsigned) const { return false; }
};

class VoiceInputSink
{
public:
	virtual ~VoiceInputSink() {}
	virtual void SetVoiceInput(unsigned port, unsigned voice, const Sample *in) = 0;
};

class FirstVoiceInput
{
public:
	virtual ~FirstVoiceInput() {}
};

class VoiceSumInput
{
public:
	virtual ~VoiceSumInput() {}
};

class SubPatchDevice;

struct SubPatchOutputRoute
{
	std::vector<SubPatchDevice *> Boxes;
	const Sample *Buffer(const Sample *source) const;
	const Spiral::Core::EventBuffer *Buffer(const Spiral::Core::EventBuffer *source) const;
};

class VoicePool
{
public:
	typedef SpiralPlugin *(*Lookup)(int id, void *host);
	struct Wire
	{
		int OutputID, OutputPort, InputID, InputPort;
	};

	VoicePool();
	~VoicePool();
	void SetLookup(Lookup find, void *host);

	void Add(int id, SpiralPlugin *device, const Spiral::Core::DeviceClass &kind, unsigned voices,
		const HostInfo *info, const std::string &sidecars);
	bool Holds(int id) const
	{
		return m_Members.count(id) != 0;
	}

	void SumOut(const Wire &wire, int size);
	void Feed(const Wire &wire, bool sourceHere);
	void FeedFrom(const Wire &wire, const VoicePool *sourcePool);
	void FeedFrom(const Wire &wire, const VoicePool *sourcePool, const SubPatchOutputRoute &route);

	void Run(int id, SpiralPlugin *device, bool copies, bool reset, unsigned long frame);
	void Mend(int id, pthread_mutex_t *gate);
	unsigned GuardTrips(int id) const;
	void ClearSound(int id);

	void ChangeAudioFormat(int id, int frames);
	bool Follow();

	void Clear();
	void Clear(bool rebuilding);

private:
	struct Member
	{
		std::vector<SpiralPlugin *> Copies;
		std::string State, Key;
	};
	struct Sum
	{
		int Port;
		Sample *Buffer;
	};

	SpiralPlugin *Find(int id) const
	{
		return m_Find ? m_Find(id, m_Host) : 0;
	}

	std::map<int, Member> m_Members;
	std::map<int, std::vector<Sum> > m_Sums;
	std::vector<Wire> m_Restore;
	Lookup m_Find;
	void *m_Host;
};

#endif
