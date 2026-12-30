// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SUBPATCH_DEVICE_H
#define SUBPATCH_DEVICE_H

#include "Device.h"
#include "EventBuffer.h"
#include "GraphSort.h"
#include "PatchDescription.h"
#include "VoicePool.h"

class BoundaryPort
{
public:
	BoundaryPort(): InnerID(-1), InnerPort(-1) {}
	BoundaryPort(int id, int port, const std::string &name, const std::string &type = std::string()):
		InnerID(id), InnerPort(port), Name(name), Type(type) {}

	bool IsEvent() const
	{
		return Type == "MusicalEventPort";
	}

	int InnerID;
	int InnerPort;
	std::string Name;
	std::string Type;
};

class SubPatchDevice : public Spiral::Core::Device
{
public:
	static const Spiral::Core::DeviceClass &Class();

	SubPatchDevice();
	virtual void Execute();
	virtual void Reset();
	virtual bool Forget();
	virtual void Describe(Spiral::Core::Description &d) {}
	virtual void Apply(Spiral::Core::Description::Reader &r) {}
	virtual bool GeneratePanel(std::string &Document);

	const Spiral::Core::SubPatchConfig &Config() const { return m_Config; }
	void SetConfig(const Spiral::Core::SubPatchConfig &config);
	bool TakeSettings();

	Spiral::File::DocumentSection Document;
	unsigned DocumentVoices;
	Spiral::BoundPanel Panel;
	unsigned PanelGeneration() { return m_PanelRevision; }
	void PanelChanged()
	{
		++m_PanelRevision;
	}

	typedef SpiralPlugin *(*PanelLookup)(const SubPatchDevice &, const std::string &, void *);
	void SetPanelLookup(PanelLookup lookup)
	{
		m_PanelLookup = lookup;
	}

	SpiralPlugin *PanelChild(const std::string &id) const
	{
		return m_PanelLookup ? m_PanelLookup(*this, id, m_Host) : NULL;
	}

	std::vector<BoundaryPort> Inputs, Outputs;
	void PortsChanged();

	GraphSort &Graph() { return m_Graph; }
	void ClearGraph();
	bool UsesBuffers() const
	{
		return m_Config.Mode == "Isolated" && m_Config.Link == "Buffer";
	}

	void ClearBuffers();
	void ConfigureBuffers(long requested);
	void ResizeBuffers();
	const Sample *Buffer(const Sample *source);
	const Spiral::Core::EventBuffer *Buffer(const Spiral::Core::EventBuffer *source);
	typedef void (*MemberStep)(int id, void *host);
	void SetMemberStep(MemberStep step, void *host)
	{
		m_Step = step;
		m_Host = host;
	}

	VoicePool &Voices() { return m_Pool; }

private:
	void RunMembers();

	template<class T> struct BufferedOutput
	{
		T Published;
		std::vector<T> Blocks;
	};

	typedef std::map<const Sample *, BufferedOutput<Sample> > AudioBuffers;
	typedef std::map<const Spiral::Core::EventBuffer *, BufferedOutput<Spiral::Core::EventBuffer> > EventBuffers;
	AudioBuffers m_AudioBuffers;
	EventBuffers m_EventBuffers;
	void SilenceBuffers();
	size_t m_BlockIndex, m_FilledBlocks, m_DelayBlocks;
	long m_RequestedFrames;
	bool m_BuffersValid;
	unsigned m_PanelRevision;
	PanelLookup m_PanelLookup;
	GraphSort m_Graph;
	VoicePool m_Pool;
	MemberStep m_Step;
	void *m_Host;
	Spiral::Core::SubPatchConfig Settings();

	Spiral::Core::SubPatchConfig m_Config;
	Spiral::Core::SetProperty m_Mode, m_Link;
	Spiral::Core::UnsignedProperty m_BufferFrames, m_Voices;
	Spiral::Core::StringProperty m_LinkName;
	Spiral::Core::ToggleProperty m_PolyOutput;
};

#endif
