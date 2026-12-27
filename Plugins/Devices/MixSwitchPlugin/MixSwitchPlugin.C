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
#include "MixSwitchPlugin.h"
#include <stdio.h>
#include "Finite.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

#include <config.h>

extern "C" {
const char *SpiralPlugin_GetHostVersion()
{
	return PACKAGE_VERSION;
}

const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}


   SpiralPlugin* SpiralPlugin_CreateInstance () { return new MixSwitchPlugin; }

int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_DEVICE;
}


   const char** SpiralPlugin_GetIcon () { return SpiralIcon_xpm; }

   int SpiralPlugin_GetID () { return 126; }

   string SpiralPlugin_GetName()
   {
       return "MixSwitch";
   }

   string SpiralPlugin_GetGroupName() { return "Maths/Logic"; }
}

///////////////////////////////////////////////////////

MixSwitchPlugin::MixSwitchPlugin () :
m_Triggered (false)
{
	m_SwitchPos = SignedProperty(DefaultLinearFlags | Property::Internal, 1, 0, 100, 1, 1);
  m_Chans = SignedProperty(DefaultLinearFlags, 2, 1, 100, 1, 1);
  RegisterSharedProperty(m_Chans, "Chans", "Number of channels");
  RegisterSharedProperty(m_SwitchPos, "SwitchPos", "Selected input");
  m_GUIArgs.Switch = 1;
  m_GUIArgs.Echo = 1;
  m_GUIArgs.Auto = false;
  m_PluginInfo.Name = "MixSwitch";
  m_PluginInfo.Width = 80;
  m_PluginInfo.Height = 80;
  CreatePorts ();

	SetString(DeviceName, "MixSwitch");
	SetUnsigned(DeviceVersion, 1);
  // Switch Position <- GUI
  m_AudioCH->Register ("Switch", &m_GUIArgs.Switch);
  // Switch Position -> GUI
  m_AudioCH->Register ("Echo", &m_GUIArgs.Echo, ChannelHandler::OUTPUT);
  // Auto Mode (Switch position is controlled by CV or Clock = True, Switch Position controlled by GUI = False
  m_AudioCH->Register ("Auto", &m_GUIArgs.Auto, ChannelHandler::OUTPUT);
}

MixSwitchPlugin::~MixSwitchPlugin () {
}

PluginInfo &MixSwitchPlugin::Initialise (const HostInfo *Host) {
  return SpiralPlugin::Initialise (Host);
}



void MixSwitchPlugin::ExecuteCommands () {
  if (m_AudioCH->IsCommandWaiting ()) {
    switch (m_AudioCH->GetCommand()) {
      case SETCHANS:
		  SetChans(AsSigned(m_Chans));
                      break;
    }
  }
}
void MixSwitchPlugin::CreatePorts (int n, bool AddPorts) {
  int c;
  m_PluginInfo.NumInputs = 2 + n;
  m_PluginInfo.PortTips.push_back ("CV");
  m_PluginInfo.PortTips.push_back ("Clock");
  char t[256];
  for (c=1; c<=n; c++) {
    snprintf(t, sizeof(t), "In %d", c);
    m_PluginInfo.PortTips.push_back (t);
  }
  m_PluginInfo.NumOutputs = 2;
  m_PluginInfo.PortTips.push_back ("CV");
  m_PluginInfo.PortTips.push_back ("Out");
  if (AddPorts) {
    for (c=0; c<m_PluginInfo.NumInputs; c++) AddInput();
    for (c=0; c<m_PluginInfo.NumOutputs; c++) AddOutput();
  }
}

void MixSwitchPlugin::SetChans (int n) {
  // once to clear the connections with the current info
  // do we need this????
  UpdatePluginInfoWithHost();
  // Things can get a bit confused deleting and adding inputs
  // so we just chuck away all the ports...
  RemoveAllInputs ();
  RemoveAllOutputs ();
  m_PluginInfo.NumInputs = 0;
  m_PluginInfo.NumOutputs = 0;
  m_PluginInfo.PortTips.clear ();
  // ... and then create some new ones
  CreatePorts (n, true);
  AsSigned(m_Chans) = n;
  // do the actual update
  UpdatePluginInfoWithHost ();
}


void MixSwitchPlugin::Reset()
{
	ResetPorts();
	AsSigned(m_SwitchPos) = 1;
	m_Triggered = false;

	AsSigned(m_Chans) = m_PluginInfo.NumInputs - 2;
	m_GUIArgs.Switch = 1;
	m_GUIArgs.Echo = 1;
	m_GUIArgs.Auto = false;
}

void MixSwitchPlugin::Execute() {
  float f;
  int p;
  int NumChans = m_PluginInfo.NumInputs - 2;
  for (int n=0; n<m_HostInfo->BUFSIZE; n++) {
    if (InputExists (0)) {
      m_GUIArgs.Auto = true;
      // Check the Switch Pos CV Value
      const float selection = GetInput (0, n);
      AsSigned(m_SwitchPos) = Spiral::Core::IsFinite (selection) &&
          selection > -2.0f && selection < NumChans + 1 ? int (selection) : 1;
    }
    else if (InputExists (1)) {
      m_GUIArgs.Auto = true;
      // Check the trigger CV value
      if (GetInput (1, n) < 0.01) {
        m_Triggered = false;
      }
      else {
        if (!m_Triggered) {
          m_Triggered = true;
          AsSigned(m_SwitchPos) = AsSigned(m_SwitchPos) >= NumChans ? 1 : AsSigned(m_SwitchPos) + 1;
        }
      }
    }
    else {
      m_GUIArgs.Auto = false;
      AsSigned(m_SwitchPos) = m_GUIArgs.Switch;
    }

    if (AsSigned(m_SwitchPos) < -1 || AsSigned(m_SwitchPos) > NumChans)
		AsSigned(m_SwitchPos) = 1;
    m_GUIArgs.Echo = AsSigned(m_SwitchPos);
    SetOutput (0, n, AsSigned(m_SwitchPos));
    p = AsSigned(m_SwitchPos) + 1; // SwitchPos 1 = Port 2, and so on
    if (InputExists (p)) f=GetInput (p, n);
    else f=0.0;
    SetOutput (1, n, f);
  }
}

void MixSwitchPlugin::Describe(Spiral::Core::Description &d) {
  d.Value(m_Version).Separator(" ").Value(AsSigned(m_Chans)).Separator(" ").Value(AsSigned(m_SwitchPos)).Separator(" ");
}

void MixSwitchPlugin::Apply(Spiral::Core::Description::Reader &r) {
  int Version;
  r.Value(Version).Value(AsSigned(m_Chans)).Value(AsSigned(m_SwitchPos));
  m_Chans.Clamp();
  SetChans (AsSigned(m_Chans));
}
