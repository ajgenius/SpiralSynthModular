/*  SpiralSound
 *  Copyleft (C) 2002 David Griffiths <dave@pawfal.org>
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

#include <algorithm>

#include "SpiralPlugin.h"
#include "SampleFeed.h"
#include "EventBuffer.h"
#include "SignalGuard.h"

using namespace std;

static const unsigned GuardPatience = 8, GuardLongest = 128, GuardCalm = 64;

SpiralPlugin::SpiralPlugin()
{
	m_HostInfo=NULL;
	m_Version=1;
	m_PluginInfo.Name="BasePlugin";
	m_PluginInfo.Width=100;
	m_PluginInfo.Height=100;
	m_PluginInfo.NumInputs=0;
	m_PluginInfo.NumOutputs=0;
	UpdateInfo=NULL;
	cb_Update=NULL;
	m_Parent=NULL;
	m_HostID=-1;
	m_IsTerminal=false;
	m_IsDead=false;
	m_GuardRun=m_GuardCalm=m_Mended=0;
	m_GuardPatience=GuardPatience;
	m_Broken=false;
	m_AudioCH = new ChannelHandler;
}

SpiralPlugin::~SpiralPlugin()
{
	RemoveAllOutputs();	
	RemoveAllInputs();	
	delete m_AudioCH;
	for (int n=0; n<m_FeedCount.load(SSMCompat::Relaxed); n++)
		delete m_Feeds[n].Feed;
}

bool SpiralPlugin::Kill() 
{
	m_IsDead = true; 
	return true;
}

void LiveAudioFormat::Apply(SpiralPlugin &device)
{
	LiveAudioFormat *live = dynamic_cast<LiveAudioFormat *>(&device);

	if (live)
		live->ChangeAudioFormat();
	else
		device.Reset();
}

// Anchor the protocol's RTTI in libspiralcore so RTLD_LOCAL devices and
// the host share one identity, including with libc++ on macOS.
StablePortLayout::~StablePortLayout() {}
OptionalInputs::~OptionalInputs() {}
HostedPlugin::~HostedPlugin() {}

void SpiralPlugin::ResetPorts() 
{
	for (int n=0; n<m_PluginInfo.NumOutputs; n++)
	{
		m_Output[n]->Clear();
		m_Output[n]->Allocate(m_HostInfo->BUFSIZE);
	}
}

void SpiralPlugin::StreamOut(std::ostream &s)
{
	Spiral::Core::Description d;
	d.UsePositionalText();
	Describe(d);
	d.Write(s);
}

void SpiralPlugin::Reset() 
{
	ResetPorts();
}

PluginInfo &SpiralPlugin::Initialise(const HostInfo *Host)
{	
	m_HostInfo=Host;

        for (int n=0; n<m_PluginInfo.NumInputs; n++)
	{
		m_Input.push_back(NULL);
	}

	for (int n=0; n<m_PluginInfo.NumOutputs; n++)
	{
		m_Output.push_back(new Sample(Host->BUFSIZE));
	}

	for (int n=0; n<m_PluginInfo.NumInputs+m_PluginInfo.NumOutputs; n++)
 	{
 		m_PluginInfo.PortTypes.push_back(0);
 	}

	return m_PluginInfo;
}

bool SpiralPlugin::GetOutput(unsigned int n, Sample **s)
{
	if (n>=m_Output.size()) return false;
	*s = m_Output[n];

	return true;
}

bool SpiralPlugin::SetInput(unsigned int n, const Sample *s)
{
	if (n>=m_Input.size()) return false;
	m_Input[n]=s;
	return true;
}

void SpiralPlugin::UpdateChannelHandler()
{
    m_AudioCH->UpdateDataNow(m_HostInfo ? m_HostInfo->FRAME : 0);
}

void SpiralPlugin::RunCommands()
{
	if (!CommandHeld())
	{
		UpdateChannelHandler();

		if (!CommandMovesPorts())
		{
			ExecuteCommands();

			return;
		}
	}

	const bool attended = m_AudioCH->HoldWaiter();

	if (attended)
	{
		ExecuteCommands();
		m_AudioCH->ReleaseWaiter();
	}

	m_CommandHeld.store(!attended, SSMCompat::Release);
}

bool SpiralPlugin::OutputsBroken() const
{
	for (std::vector<Sample*>::const_iterator i = m_Output.begin(); i != m_Output.end(); ++i)
		if (*i && !(*i)->IsEmpty() && Spiral::Core::SignalGuard::Broken((*i)->GetBuffer(), (*i)->GetLength(), std::numeric_limits<float>::max()))
			return true;

	return false;
}

bool SpiralPlugin::GuardOutputs()
{
	const float ceiling = 1e9f;
	bool broken = m_Broken;
	m_Broken = false;

	for (std::vector<Sample*>::iterator i = m_Output.begin(); i != m_Output.end(); ++i)
		if (*i && !(*i)->IsEmpty() && Spiral::Core::SignalGuard::Broken((*i)->GetBuffer(), (*i)->GetLength(), ceiling))
		{
			Spiral::Core::SignalGuard::Mend((*i)->GetNonConstBuffer(), (*i)->GetLength(), ceiling);
			broken = true;
		}

	if (!broken)
	{
		m_GuardRun = 0;
		if (m_GuardPatience > GuardPatience && ++m_GuardCalm >= GuardCalm)
		{
			m_GuardPatience = GuardPatience;
			m_GuardCalm = 0;
		}

		return false;
	}

	m_GuardCalm = 0;
	m_GuardTrips.fetch_add(1, SSMCompat::Relaxed);
	if (++m_GuardRun >= m_GuardPatience)
	{
		m_GuardRun = 0;
		m_GuardPatience = std::min(m_GuardPatience * 2, GuardLongest);
		Forget();
	}

	return true;
}

void SpiralPlugin::Mend(pthread_mutex_t *gate)
{
	if (!m_NeedsMending.load(SSMCompat::Acquire))
		return;

	pthread_mutex_lock(gate);
	m_NeedsMending.store(0, SSMCompat::Release);
	Repair *repair = m_IsDead ? NULL : StartRepair();
	pthread_mutex_unlock(gate);
	if (!repair)
		return;

	repair->Build();

	pthread_mutex_lock(gate);
	if (repair->Fit())
	{
		m_NeedsMending.store(0, SSMCompat::Release);
		++m_Mended;
	}
	pthread_mutex_unlock(gate);

	repair->Discard();

	pthread_mutex_lock(gate);
	delete repair;
	pthread_mutex_unlock(gate);
}

void SpiralPlugin::StampOutputs(unsigned long frame)
{
	for (std::vector<Sample*>::iterator i=m_Output.begin(); i!=m_Output.end(); ++i)
		if (*i) (*i)->Stamp(frame);
}

void SpiralPlugin::AddOutput()
{
	Sample* NewSample = new Sample(m_HostInfo->BUFSIZE);
	m_Output.push_back(NewSample);
}

void SpiralPlugin::RemoveOutput()
{
	vector<Sample*>::iterator si=m_Output.end();
	si--;
	delete *si;
	m_Output.erase(si);
	if (m_EventOutput.size() > m_Output.size())
	{
		delete m_EventOutput.back();
		m_EventOutput.pop_back();
	}
}

void SpiralPlugin::RemoveAllOutputs()
{
	for (vector<Sample*>::iterator i=m_Output.begin();
		 i!=m_Output.end(); i++)
	{
		delete *i;
	}

	m_Output.clear();
	for (size_t n=0; n<m_EventOutput.size(); n++)
		delete m_EventOutput[n];
	m_EventOutput.clear();
}

void SpiralPlugin::AddInput()
{
	m_Input.push_back(NULL);
}

void SpiralPlugin::RemoveInput()
{
	vector<const Sample*>::iterator si=m_Input.end();
	si--;
	m_Input.erase(si);
}

void SpiralPlugin::RemoveAllInputs()
{
	m_Input.clear();
	m_EventInput.clear();
}

bool SpiralPlugin::SetEventInput(unsigned int n, const Spiral::Core::EventBuffer *e)
{
	if (n>=m_Input.size()) return false;
	if (m_EventInput.size() <= n)
		m_EventInput.resize(n + 1, NULL);
	if (m_EventInput[n] == e)
		return true;

	m_EventInput[n]=e;
	if (MusicalInputListener *listener = dynamic_cast<MusicalInputListener *>(this))
		listener->MusicalInputChanged(n);
	return true;
}

const Spiral::Core::EventBuffer *SpiralPlugin::GetEventInput(unsigned int n) const
{
	return n<m_EventInput.size() ? m_EventInput[n] : NULL;
}

Spiral::Core::EventBuffer *SpiralPlugin::GetEventOutput(unsigned int n) const
{
	return n<m_EventOutput.size() ? m_EventOutput[n] : NULL;
}

bool SpiralPlugin::IsEventPort(bool input, unsigned int n) const
{
	const unsigned int at = input ? n : n + m_PluginInfo.NumInputs;
	return at<m_PluginInfo.PortTypes.size() && m_PluginInfo.PortTypes[at]==Sample::EVENT;
}

void SpiralPlugin::UpdatePluginInfoWithHost()
{
	if (UpdateInfo!=NULL)
	{
		UpdateInfo(m_HostID,(void*)&m_PluginInfo);
	}
}
void SpiralPlugin::SetUpdateInfoCallback(int ID, void(*s)(int, void *))
{
	m_HostID=ID;
	UpdateInfo=s;
}

void SpiralPlugin::SetInPortType(PluginInfo &pinfo, int port, Sample::SampleType type)
{
    pinfo.PortTypes[port] = type;
}

void SpiralPlugin::SetOutPortType(PluginInfo &pinfo, int port, Sample::SampleType type)
{
	pinfo.PortTypes[port+m_PluginInfo.NumInputs] = type;
	GetOutputBuf(port)->setSampleType(type);
	if (type == Sample::EVENT)
	{
		if (m_EventOutput.size() <= (size_t)port)
			m_EventOutput.resize(port + 1, NULL);
		if (!m_EventOutput[port])
			m_EventOutput[port] = new Spiral::Core::EventBuffer;
	}
}

Spiral::Core::SampleFeed *SpiralPlugin::RequestFeed(bool output, int port, bool ordered, FeedKind kind)
{
	if (port < 0 || port >= (output ? m_PluginInfo.NumOutputs : m_PluginInfo.NumInputs))
		return NULL;

	const size_t at = (output ? m_PluginInfo.NumInputs : 0) + (size_t)port;
	if (at >= m_PluginInfo.PortTypes.size())
		return NULL;

	const int type = m_PluginInfo.PortTypes[at];
	const bool control = output && type == Sample::CONTROL && kind == Signal;
	if (type != Sample::AUDIO && !control)
		return NULL;

	for (int n=0; n<m_FeedCount.load(SSMCompat::Relaxed); n++)
	{
		if (m_Feeds[n].Output == output && m_Feeds[n].Port == port && m_Feeds[n].Feed->Ordered() == ordered)
		{
			if (!m_Feeds[n].Users.load(SSMCompat::Acquire))
				m_Feeds[n].Feed->Discard();

			m_Feeds[n].Users.fetch_add(1);
			m_FeedUsers.fetch_add(1);
			return m_Feeds[n].Feed;
		}
	}

	const int next = m_FeedCount.load(SSMCompat::Relaxed);
	if (next >= MaxFeeds)
		return NULL;

	FeedSlot &slot=m_Feeds[next];
	slot.Output=output;
	slot.Port=port;
	slot.Feed = new Spiral::Core::SampleFeed(ordered);
	slot.Users.store(1, SSMCompat::Relaxed);
	__sync_synchronize();
	m_FeedCount.fetch_add(1);
	m_FeedUsers.fetch_add(1);

	return slot.Feed;
}

void SpiralPlugin::ReleaseFeed(Spiral::Core::SampleFeed *feed)
{
	for (int n=0; n<m_FeedCount.load(SSMCompat::Relaxed); n++)
	{
		if (feed && m_Feeds[n].Feed==feed && m_Feeds[n].Users.load(SSMCompat::Relaxed)>0)
		{
			m_Feeds[n].Users.fetch_add(-1);
			m_FeedUsers.fetch_add(-1);
			return;
		}
	}
}

void SpiralPlugin::PublishHeldFeeds()
{
	const int count = m_FeedCount.load(SSMCompat::Acquire);

	for (int n=0; n<count; n++)
	{
		const FeedSlot &slot=m_Feeds[n];
		if (!slot.Users.load(SSMCompat::Acquire))
			continue;

		const Sample *block=NULL;
		if (slot.Output)
		{
			if (slot.Port < (int)m_Output.size())
				block = m_Output[slot.Port];
		}
		else if (slot.Port<(int)m_Input.size())
		{
			Spiral::Core::DisplayInputSource *monitor = dynamic_cast<Spiral::Core::DisplayInputSource *>(this);
			block = monitor ? monitor->DisplayInput(slot.Port) : m_Input[slot.Port];
		}

		if (block)
			slot.Feed->Publish(block->GetBuffer(), block->GetLength());
		else
			slot.Feed->Publish(NULL, 0);
	}
}
