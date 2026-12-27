/*  SpiralSound
 *  Copyleft (C) 2002 Andy Preston <andy@clublinux.co.uk>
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
#include "MeterPlugin.h"
#include "SpiralIcon.xpm"
#include <stdio.h>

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


SpiralPlugin* SpiralPlugin_CreateInstance() { return new MeterPlugin; }

int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_DEVICE;
}


const char** SpiralPlugin_GetIcon() { return SpiralIcon_xpm; }

int SpiralPlugin_GetID() { return 123; }

string SpiralPlugin_GetName()
{
	return "Meter";
}

string SpiralPlugin_GetGroupName() { return "InputOutput"; }

}

MeterPlugin::MeterPlugin():
m_Data (NULL),
m_DataSize (0),
m_DataReady (false)
{
	m_VUMode = ToggleProperty(Property::WriteOnly, true);
	RegisterSharedProperty(m_VUMode, "VUMode", "VU or min/max");
  m_PluginInfo.Name = "Meter";
  m_PluginInfo.Width = 230;
  m_PluginInfo.Height = 128;
  m_PluginInfo.NumInputs = 1;
  m_PluginInfo.NumOutputs = 1;
  m_PluginInfo.PortTips.push_back ("Input");
  m_PluginInfo.PortTips.push_back ("Output");
  m_AudioCH->Register ("DataReady", &m_DataReady, ChannelHandler::OUTPUT);
  m_AudioCH->Register ("DataSizeChanged", &m_DataSizeChanged, ChannelHandler::OUTPUT);  
  m_AudioCH->Register ("DataSize", &m_DataSize, ChannelHandler::OUTPUT);  

  m_Version = 1;
}

MeterPlugin::~MeterPlugin() {
  if (m_Data != NULL) delete m_Data;
}

PluginInfo &MeterPlugin::Initialise (const HostInfo *Host) {
  PluginInfo& Info = SpiralPlugin::Initialise (Host);
  m_DataSize = Host->BUFSIZE;
  m_Data = new float[m_DataSize];
  m_AudioCH->RegisterData ("AudioData", ChannelHandler::OUTPUT, m_Data, m_DataSize * sizeof (float));
  return Info;
}



void MeterPlugin::Reset()
{
	ResetPorts();
	m_DataReady = false;
	delete m_Data;
	m_DataSize = m_HostInfo->BUFSIZE;
	m_Data = new float[m_DataSize];
	m_DataSizeChanged = true;
}

void MeterPlugin::Execute() {
     // Just copy the data through.
     m_DataReady = InputExists (0);
     if (GetOutputBuf (0)) GetOutputBuf (0)->Zero();
     if (m_DataReady) {
        GetOutputBuf (0)->Mix (*GetInput(0), 0);
        memcpy (m_Data, GetInput (0)->GetBuffer (), m_DataSize * sizeof (float));
     }
}

void MeterPlugin::ExecuteCommands () {
  if (m_AudioCH->IsCommandWaiting ()) {
    switch (m_AudioCH->GetCommand()) {
      case UPDATEDATASIZE :
      {
        m_AudioCH->ReplaceData("AudioData", m_Data, m_DataSize*sizeof(float));
        m_DataSizeChanged = false;			
      }	
      break;

      case (SETVU):
		  AsBoolean(m_VUMode) = true;
                     break;
      case (SETMM):
		  AsBoolean(m_VUMode) = false;
                     break;
    }
  }
}

void MeterPlugin::Describe(Spiral::Core::Description &d) {
  d.Value(m_Version).Separator(" ").Value(AsBoolean(m_VUMode)).Separator(" ");
}

void MeterPlugin::Migrate(Spiral::Core::Description &d) {
  if (!d.Values().empty())
    return;

  d.Value(1).Value(AsBoolean(m_VUMode));
}

void MeterPlugin::Apply(Spiral::Core::Description::Reader &r) {
  int Version;
  r.Value(Version);
  r.Value(AsBoolean(m_VUMode));
}
