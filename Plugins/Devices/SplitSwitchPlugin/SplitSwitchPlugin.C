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
#include "SplitSwitchPlugin.h"
#include <stdio.h>
#include "Finite.h"
#include "SpiralIcon.xpm"

using namespace std;
using namespace Spiral::Core;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new SplitSwitchPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

SplitSwitchPlugin::SplitSwitchPlugin () :
m_ClockStart(Property::WriteOnly | Property::Internal, -1, -1, 256, 1, 1),
m_Position (0),
m_Triggered (false)
{
	m_SwitchPos = SignedProperty(DefaultLinearFlags, 1, 0, 100, 1, 1);
	RegisterSharedProperty(m_SwitchPos, "Switch", "Selected output");
	RegisterSharedProperty(m_ClockStart, "Clock Start", "Initial output when clocked");
  m_Chans = SignedProperty(DefaultLinearFlags, 2, 2, 256, 1, 1);
  RegisterSharedPropertyWithKey(m_Chans, "Chans", "Chans", "Number of channels");
  m_Echo = UnsignedProperty(Property::ReadOnly, 0, 0, 0, 0, 0);
  RegisterSharedProperty(m_Echo, "Echo", "The output in effect");
  m_Auto = ToggleProperty(Property::ReadOnly, false);
  RegisterSharedProperty(m_Auto, "Auto", "Switched by the CV or the clock");
  m_PluginInfo.Name = "SplitSwitch";
  m_PluginInfo.Width = 80;
  m_PluginInfo.Height = 80;
  m_PluginInfo.NumInputs = 3;
  m_PluginInfo.NumOutputs = 3;
  m_PluginInfo.PortTips.push_back ("CV");
  m_PluginInfo.PortTips.push_back ("Clock");
  m_PluginInfo.PortTips.push_back ("In");
  m_PluginInfo.PortTips.push_back ("CV");
  m_PluginInfo.PortTips.push_back ("Out 1");
  m_PluginInfo.PortTips.push_back ("Out 2");

	SetUnsigned(DeviceVersion, 1);
}

SplitSwitchPlugin::~SplitSwitchPlugin () {
}

PluginInfo &SplitSwitchPlugin::Initialise (const HostInfo *Host) {
  return SpiralPlugin::Initialise (Host);
}

void SplitSwitchPlugin::ExecuteCommands () {
  if (AsSigned(m_Chans) != GetChans())
	  SetChans(AsSigned(m_Chans));
}

void SplitSwitchPlugin::SetChans (int n) {
  // once to clear the connections with the current info
  UpdatePluginInfoWithHost();
  while (n > m_PluginInfo.NumOutputs - 1) {
    m_PluginInfo.NumOutputs++;
    char t[256];
    snprintf(t, sizeof(t), "Out %d", m_PluginInfo.NumOutputs - 1);
    m_PluginInfo.PortTips.push_back (t);
    AddOutput ();
  }
  while (n < m_PluginInfo.NumOutputs - 1) {
    m_PluginInfo.PortTips.pop_back ();
    RemoveOutput();
    m_PluginInfo.NumOutputs--;
  }

  AsSigned(m_Chans) = n;
  // do the actual update
  UpdatePluginInfoWithHost ();
}

void SplitSwitchPlugin::Reset()
{
	ResetPorts();
	m_Triggered=false;
	m_Position = ClockStart();
	AsUnsigned(m_Echo) = m_Position;
}

void SplitSwitchPlugin::Execute() {
  int n;
  int NumChans = m_PluginInfo.NumOutputs - 1;
  for (n=1; n<m_PluginInfo.NumOutputs; n++) GetOutputBuf(n)->Zero();
  if (InputExists (2)) {
    for (n=0; n<m_HostInfo->BUFSIZE; n++) {
      if (InputExists (0)) {
				AsBoolean(m_Auto) = true;
        // Check the Switch Pos CV Value
        const float selection = GetInput(0, n);
				m_Position = Spiral::Core::IsFinite(selection) && selection > -1.0f && selection < NumChans + 1
				                 ? int(selection)
				                 : 1;
      }
      else if (InputExists (1)) {
				AsBoolean(m_Auto) = true;
        // Check the trigger CV value
        if (GetInput (1, n) < 0.01) {
          m_Triggered = false;
        }
        else {
          if (!m_Triggered) {
            m_Triggered = true;
						m_Position = m_Position + 1;
          }
        }
      }
      else {
				AsBoolean(m_Auto) = false;
				m_Position = AsSigned(m_SwitchPos);
      }

      if (m_Position < 0 || m_Position > NumChans)
				m_Position = 1;
			AsUnsigned(m_Echo) = m_Position;
      SetOutput (0, n, m_Position);
      SetOutput (m_Position, n, GetInput (2, n));
    }
  }
}

int SplitSwitchPlugin::ClockStart()
{
	const int start = AsSigned(m_ClockStart);
	return start >= 0 && start <= GetChans() ? start : GetSwitch();
}

void SplitSwitchPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version).Separator(" ").Value(m_Chans).Separator(" ").Value(m_SwitchPos).Separator(" ");
	if (AsSigned(m_ClockStart) >= 0 && AsSigned(m_ClockStart) <= GetChans())
		d.Value(m_ClockStart).Separator(" ");
}

void SplitSwitchPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version;
	r.Value(version).Value(m_Chans);
	m_Chans.Clamp();
	SetChans(AsSigned(m_Chans));

	AsSigned(m_SwitchPos) = 1;
	AsSigned(m_ClockStart) = -1;
	if (r.Named())
	{
		r.Value(m_SwitchPos);
		if (GetSwitch() < 0)
			AsSigned(m_SwitchPos) = 1;
	}

	r.Value(m_ClockStart);
	if (AsSigned(m_ClockStart) < 0 || AsSigned(m_ClockStart) > GetChans())
		AsSigned(m_ClockStart) = -1;

	m_Position = ClockStart();
	AsUnsigned(m_Echo) = m_Position;
}
