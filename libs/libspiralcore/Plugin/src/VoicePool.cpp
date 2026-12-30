// SPDX-License-Identifier: GPL-2.0-or-later
#include "VoicePool.h"
#include "DeviceClassRegistry.h"
#include "SpiralPlugin.h"
#include "Sample.h"

#include <sstream>

static std::string ReadVoiceKey(const VoiceStateKey &source)
{
	Spiral::Core::Description key;
	source.DescribeVoiceKey(key);
	std::ostringstream text;
	key.Write(text);

	return text.str();
}

VoicePool::VoicePool(): m_Find(0), m_Host(0)
{
}

VoicePool::~VoicePool()
{
	Clear();
}

void VoicePool::SetLookup(Lookup find, void *host)
{
	m_Find = find;
	m_Host = host;
}

void VoicePool::Add(int id, SpiralPlugin *device, const Spiral::Core::DeviceClass &kind, unsigned voices,
	const HostInfo *info, const std::string &sidecars)
{
	if (dynamic_cast<VoiceOutputSource *>(device))
	{
		m_Members[id];
		device->SetVoice(device, 0, voices);
		return;
	}

	Spiral::Core::Description state;
	device->Describe(state);
	std::vector<SpiralPlugin *> &copies = m_Members[id].Copies;
	const VoiceCopySource *source = dynamic_cast<const VoiceCopySource *>(device);

	for (unsigned v = 1; v < voices; ++v)
	{
		SpiralPlugin *copy = source ? source->CreateVoiceCopy() : kind.CreateInstance();
		if (!copy)
			break;
		if (source)
			copy->Named(kind.Name);
		copy->Initialise(info);
		Spiral::Core::Description::Reader values(state);
		copy->Apply(values);
		copies.push_back(copy);
	}

	device->SetVoice(device, 0, copies.size() + 1);
	for (size_t v = 0; v < copies.size(); ++v)
	{
		copies[v]->SetVoice(device, v + 1, copies.size() + 1);
		copies[v]->LoadExternalFiles(sidecars, id);
	}

	std::ostringstream text;
	state.Write(text);
	m_Members[id].State = text.str();

	if (const VoiceStateKey *source = dynamic_cast<const VoiceStateKey *>(device))
		m_Members[id].Key = ReadVoiceKey(*source);
}

void VoicePool::SumOut(const Wire &wire, int size)
{
	VoiceOutputSource *single = dynamic_cast<VoiceOutputSource *>(Find(wire.OutputID));
	SpiralPlugin *dest = Find(wire.InputID);

	if (dynamic_cast<FirstVoiceInput *>(dest) || (single && !single->SumsVoices(wire.OutputPort)))
		return;

	std::vector<Sum> &sums = m_Sums[wire.OutputID];
	Sample *sum = 0;
	for (size_t s = 0; s < sums.size() && !sum; ++s)
		if (sums[s].Port == wire.OutputPort)
			sum = sums[s].Buffer;
	if (!sum)
	{
		Sum added = {wire.OutputPort, new Sample(size)};
		sums.push_back(added);
		sum = added.Buffer;
	}
	if (dest)
		dest->SetInput(wire.InputPort, sum);
	m_Restore.push_back(wire);
}

void VoicePool::Feed(const Wire &wire, bool sourceHere)
{
	FeedFrom(wire, sourceHere ? this : NULL);
}

void VoicePool::FeedFrom(const Wire &wire, const VoicePool *sourcePool)
{
	FeedFrom(wire, sourcePool, SubPatchOutputRoute());
}

void VoicePool::FeedFrom(const Wire &wire, const VoicePool *sourcePool, const SubPatchOutputRoute &route)
{
	std::map<int, Member>::iterator into = m_Members.find(wire.InputID);
	SpiralPlugin *visible = Find(wire.InputID);

	if (into == m_Members.end() || !visible)
		return;

	std::vector<SpiralPlugin *> &copies = into->second.Copies;
	const std::vector<SpiralPlugin *> *sources = NULL;

	if (sourcePool)
	{
		std::map<int, Member>::const_iterator from = sourcePool->m_Members.find(wire.OutputID);
		if (from != sourcePool->m_Members.end())
			sources = &from->second.Copies;
	}

	if (visible->IsEventPort(true, wire.InputPort))
	{
		for (size_t v = 0; v < copies.size(); ++v)
			copies[v]->SetEventInput(wire.InputPort, sources && v < sources->size()
				? route.Buffer((*sources)[v]->GetEventOutput(wire.OutputPort))
				: visible->GetEventInput(wire.InputPort));
		return;
	}

	VoiceOutputSource *outputs = !sources ? NULL
		: dynamic_cast<VoiceOutputSource *>(Find(wire.OutputID));

	if (VoiceInputSink *sink = dynamic_cast<VoiceInputSink *>(visible))
		for (unsigned v = 1;; ++v)
		{
			Sample *out = 0;

			if (outputs)
				out = outputs->VoiceOutput(wire.OutputPort, v);
			else if (!sources || v - 1 >= sources->size() || !(*sources)[v - 1]->GetOutput(wire.OutputPort, &out))
				out = 0;

			if (!out)
				break;

			sink->SetVoiceInput(wire.InputPort, v, route.Buffer(out));
		}

	for (size_t v = 0; v < copies.size(); ++v)
	{
		const Sample *in = visible->GetInput(wire.InputPort);
		Sample *out = 0;
		if (outputs && (out = outputs->VoiceOutput(wire.OutputPort, v + 1)))
			in = route.Buffer(out);
		else if (sources && !sources->empty())
			in = v < sources->size() && (*sources)[v]->GetOutput(wire.OutputPort, &out) ? route.Buffer(out) : NULL;
		else if (outputs && outputs->VoiceOutput(wire.OutputPort, 1))
			in = NULL;
		copies[v]->SetInput(wire.InputPort, in);
	}
}

void VoicePool::Mend(int id, pthread_mutex_t *gate)
{
	std::map<int, Member>::iterator member = m_Members.find(id);
	for (size_t v = 0; member != m_Members.end() && v < member->second.Copies.size(); ++v)
		member->second.Copies[v]->Mend(gate);
}

unsigned VoicePool::GuardTrips(int id) const
{
	unsigned trips = 0;
	std::map<int, Member>::const_iterator member = m_Members.find(id);
	for (size_t v = 0; member != m_Members.end() && v < member->second.Copies.size(); ++v)
		trips += member->second.Copies[v]->GuardTrips();

	return trips;
}

void VoicePool::ClearSound(int id)
{
	std::map<int, Member>::iterator member = m_Members.find(id);
	for (size_t v = 0; member != m_Members.end() && v < member->second.Copies.size(); ++v)
		member->second.Copies[v]->ClearSound();
}

void VoicePool::Run(int id, SpiralPlugin *device, bool copies, bool reset, unsigned long frame)
{
	std::map<int, Member>::iterator member = copies ? m_Members.find(id) : m_Members.end();
	std::vector<SpiralPlugin *> *voices = member == m_Members.end() ? 0 : &member->second.Copies;
	for (size_t v = 0; voices && v < voices->size(); ++v)
	{
		if (reset)
			(*voices)[v]->Reset();
		else
		{
			(*voices)[v]->Execute();
			(*voices)[v]->GuardOutputs();
			(*voices)[v]->StampOutputs(frame);
		}
	}

	std::map<int, std::vector<Sum> >::iterator sums = m_Sums.find(id);
	for (size_t s = 0; !reset && sums != m_Sums.end() && s < sums->second.size(); ++s)
	{
		Sample *sum = sums->second[s].Buffer, *out = 0;
		if (!device->GetOutput(sums->second[s].Port, &out) || !out)
			continue;
		*sum = *out;
		for (size_t v = 0; voices && v < voices->size(); ++v)
			if ((*voices)[v]->GetOutput(sums->second[s].Port, &out) && out)
				for (int n = 0; n < sum->GetLength() && n < out->GetLength(); ++n)
					sum->Set(n, (*sum)[n] + (*out)[n]);

		if (VoiceOutputSource *single = dynamic_cast<VoiceOutputSource *>(device))
			for (unsigned v = 1; (out = single->VoiceOutput(sums->second[s].Port, v)); ++v)
				for (int n = 0; n < sum->GetLength() && n < out->GetLength(); ++n)
					sum->Set(n, (*sum)[n] + (*out)[n]);
	}
}

void VoicePool::ChangeAudioFormat(int id, int frames)
{
	std::map<int, Member>::iterator member = m_Members.find(id);

	if (member == m_Members.end())
		return;

	for (size_t i = 0; i < member->second.Copies.size(); ++i)
		LiveAudioFormat::Apply(*member->second.Copies[i]);

	std::map<int, std::vector<Sum> >::iterator sums = m_Sums.find(id);
	if (sums != m_Sums.end())
		for (size_t i = 0; i < sums->second.size(); ++i)
			if (sums->second[i].Buffer->GetLength() != frames)
				sums->second[i].Buffer->Allocate(frames);
}

bool VoicePool::Follow()
{
	for (std::map<int, Member>::iterator m = m_Members.begin(); m != m_Members.end(); ++m)
	{
		SpiralPlugin *device = Find(m->first);
		if (!device || m->second.Copies.empty())
			continue;

		if (const VoiceStateKey *source = dynamic_cast<const VoiceStateKey *>(device))
		{
			std::string key = ReadVoiceKey(*source);
			if (key == m->second.Key)
				continue;

			m->second.Key.swap(key);
		}

		Spiral::Core::Description state;
		device->Describe(state);
		std::ostringstream text;
		state.Write(text);

		if (text.str() == m->second.State)
			continue;

		m->second.State = text.str();
		for (size_t v = 0; v < m->second.Copies.size(); ++v)
		{
			Spiral::Core::Description::Reader values(state);
			m->second.Copies[v]->Apply(values);
			Spiral::Core::Description applied;
			m->second.Copies[v]->Describe(applied);
			std::ostringstream copied;
			applied.Write(copied);

			if (copied.str() != text.str())
				return false;
		}
	}

	return true;
}

void VoicePool::Clear()
{
	Clear(false);
}

void VoicePool::Clear(bool rebuilding)
{
	for (size_t w = 0; w < m_Restore.size(); ++w)
	{
		SpiralPlugin *source = Find(m_Restore[w].OutputID);
		SpiralPlugin *dest = Find(m_Restore[w].InputID);
		Sample *out = 0;

		if (source && dest && source->GetOutput(m_Restore[w].OutputPort, &out))
			dest->SetInput(m_Restore[w].InputPort, out);
	}

	m_Restore.clear();
	for (std::map<int, Member>::iterator m = m_Members.begin(); m != m_Members.end(); ++m)
	{
		SpiralPlugin *device = Find(m->first);
		if (device && !(rebuilding && (dynamic_cast<VoiceOutputSource *>(device)
		    || dynamic_cast<VoiceCopySource *>(device))))
			device->SetVoice(device, 0, 1);
		for (size_t v = 0; v < m->second.Copies.size(); ++v)
			delete m->second.Copies[v];
	}

	m_Members.clear();
	for (std::map<int, std::vector<Sum> >::iterator s = m_Sums.begin(); s != m_Sums.end(); ++s)
		for (size_t n = 0; n < s->second.size(); ++n)
			delete s->second[n].Buffer;
	m_Sums.clear();
}
