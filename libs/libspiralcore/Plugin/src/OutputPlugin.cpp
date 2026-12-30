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

#include "OutputPlugin.h"
#include "OutputIcon.xpm"
#include "DeviceClassRegistry.h"
#include "Finite.h"
#include <algorithm>
#include <iostream>

using namespace std;

static SpiralPlugin *CreateInstance() { return new OutputPlugin; }

const unsigned char *OutputManifest(size_t *size);

const Spiral::Core::DeviceClass &OutputPlugin::Class()
{
	static Spiral::Core::DeviceClass device;

	if (device.ID < 0)
	{
		size_t size = 0;
		const unsigned char *manifest = OutputManifest(&size);
		std::string error;

		if (!Spiral::Core::DeviceClassRegistry::ReadManifest(manifest, size, device, error))
			std::cerr << "Output: " << error << std::endl;

		device.Icon = SpiralIcon_xpm;
	device.IconName = "OutputPlugin";
	device.Create = CreateInstance;
	}

	return device;
}

static const Spiral::Core::BuiltinDevice Registration(OutputPlugin::Class);

OutputPlugin::OutputPlugin() :
m_Volume(1.0f),
m_Hub(AudioTransportHub::Get()),
m_DeviceMode(OUTPUT),
m_Registered(false)
{
	m_IsTerminal=true;
	m_NotifyOpenOut=false;
	TransportModeChanged(SessionMode());
	m_AudioCH->Register("Mode",&m_ReportedMode,ChannelHandler::OUTPUT);
	m_PluginInfo.Name="Output";
	m_PluginInfo.Width=100;
	m_PluginInfo.Height=100;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Left In");
	m_PluginInfo.PortTips.push_back("Right In");
	m_PluginInfo.PortTips.push_back("Left Out");
	m_PluginInfo.PortTips.push_back("Right Out");
	m_AudioCH->Register ("Volume", &m_Volume);
	m_AudioCH->Register ("OpenOut", &m_NotifyOpenOut, ChannelHandler::OUTPUT);
	const std::vector<std::string> none;
	m_AudioCH->RegisterCommand("OPENREAD", OPENREAD, none);
	m_AudioCH->RegisterCommand("OPENWRITE", OPENWRITE, none);
	m_AudioCH->RegisterCommand("OPENDUPLEX", OPENDUPLEX, none);
	m_AudioCH->RegisterCommand("CLOSE", CLOSE, none);
	m_AudioCH->RegisterCommand("SET_VOLUME", SET_VOLUME, none);
}

OutputPlugin::~OutputPlugin()
{
	Kill();
}

PluginInfo &OutputPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo& Info= SpiralPlugin::Initialise(Host);
	m_Hub->Attach(this,Host);
	m_Registered=true;
	TransportModeChanged(SessionMode());

	return Info;
}



bool OutputPlugin::Kill()
{
	m_IsDead=true;
	if (!m_Registered) return true;

	m_Registered=false;
	m_Hub->Detach(this);
	return true;
}

void OutputPlugin::Reset()
{
	if (m_IsDead) return;
	ResetPorts();
	m_Hub->Reconfigure();
}

void OutputPlugin::Execute()
{
	if (m_IsDead)
		return;


	const Mode mode=GetMode();
	if (mode==OUTPUT || mode==DUPLEX)
		Client()->SendStereo(GetInput(0),GetInput(1));

	if (mode==INPUT || mode==DUPLEX)
		Client()->GetStereo(GetOutputBuf(0),GetOutputBuf(1));
	else
	{
		for (int i = 0; i < 2; ++i)
			if (!GetOutputBuf(i)->IsEmpty())
				GetOutputBuf(i)->Zero();
	}
}

void OutputPlugin::TransportModeChanged(int transport)
{
	const int directions = transport & m_DeviceMode & DUPLEX;
	m_ReportedMode = transport == NO_MODE ? NO_MODE : directions ? directions : CLOSED;
}

void OutputPlugin::SelectMode(Mode mode)
{
	m_DeviceMode = mode;
	if (m_Registered)
		m_Hub->UpdateMemberModes(this);
	TransportModeChanged(SessionMode());
}

unsigned OutputPlugin::GuardTrips() const
{
	return AudioEndpoint::GuardTrips() + (Client() ? Client()->GuardTrips() : 0);
}

void OutputPlugin::ExecuteCommands()
{
	if (m_IsDead || !m_AudioCH->IsCommandWaiting()) return;
	switch(m_AudioCH->GetCommand()) {
		case OPENREAD:
			SelectMode(INPUT);
			break;
		case OPENWRITE:
			SelectMode(OUTPUT);
			break;
		case OPENDUPLEX:
			SelectMode(DUPLEX);
			break;
		case CLOSE:
			SelectMode(CLOSED);
			break;
		case SET_VOLUME:
			Client()->SetVolume(m_Volume);
			return;
		case CLEAR_NOTIFY:
			m_NotifyOpenOut = false;
			return;
		default:
			return;
	}

	if (m_Registered)
		m_Hub->UpdateMemberModes(this, true);
}

void OutputPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(1).Separator(" ");
	d.Value(Client() ? Client()->GetVolume() : m_Volume).Key("VOLUME", "FloatProperty");
	if (!d.PositionalText())
	{
		d.Value(static_cast<int>(m_DeviceMode)).Key("MODE", "SignedProperty");
		d.Value(Backend()).Key("BACKEND", "StringProperty");
		d.Value(Destination()).Key("DESTINATION", "StringProperty");
	}
}

void OutputPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	const int backendAt = r.Find("BACKEND");
	const int destinationAt = r.Find("DESTINATION");
	if (backendAt >= 0 || destinationAt >= 0)
	{
		std::string backend = "Default", destination = "Default";
		if (backendAt >= 0)
			r.At(backendAt, backend);
		if (destinationAt >= 0)
			r.At(destinationAt, destination);
		SetRoute(backend, destination);
	}

	const int modeAt = r.Find("MODE");
	float mode;
	if (modeAt >= 0 && r.At(modeAt, mode) && mode >= INPUT && mode <= CLOSED && mode == int(mode))
		SelectMode(static_cast<Mode>(static_cast<int>(mode)));

	const int at = r.Find("VOLUME");
	float volume = 0;
	if (at < 0 || !r.At((size_t)at, volume) || !Spiral::Core::IsFinite(volume))
		return;

	m_Volume = std::max(0.0f, std::min(1.0f, volume));
	if (Client())
		Client()->SetVolume(m_Volume);
}

void OutputPlugin::ServiceAudio()
{
	if (m_IsDead || !m_Hub->IsRepresentative(this)) return;

	const bool opening=GetMode()==NO_MODE;
	m_Hub->Service();
	if (opening) m_NotifyOpenOut=GetMode()==OUTPUT;
}
