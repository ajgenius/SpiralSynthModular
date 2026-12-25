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
#include "TrigPlugin.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"

using namespace std;
using namespace Spiral::Core;

static const float PI=3.141592654;
static const float RAD=(PI/180)*360;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new TrigPlugin;
}

static const DeviceDescriptor Descriptor = {
	53, "Trig", "Maths/Logic", SpiralIcon_xpm, CreateInstance
};

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

TrigPlugin::TrigPlugin()
{
	m_Version=1;

	m_PluginInfo.Name="Trig";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=80;
	m_PluginInfo.NumInputs=1;
	m_PluginInfo.NumOutputs=1;
	m_PluginInfo.PortTips.push_back("Input");	
	m_PluginInfo.PortTips.push_back("Output");
		
	SetString(DeviceName, "Trig");
	SetUnsigned(DeviceVersion, 1);

	m_Operator = SignedProperty(DefaultLinearFlags,1,0,3, 1, 1);

	RegisterSharedProperty(m_Operator, "Operator", "Operator");
}

TrigPlugin::~TrigPlugin()
{
}

PluginInfo &TrigPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);
}



void TrigPlugin::Execute()
{	
	float Freq=0, OldFreq=0;
	
	switch (AsSigned(m_Operator))
	{
		case SIN : 
			for (int n=0; n<m_HostInfo->BUFSIZE; n++)
			{
				SetOutput(0,n,sin(GetInput(0,n)*RAD));
			} 
			break;
		case COS : 
			for (int n=0; n<m_HostInfo->BUFSIZE; n++)
			{
				SetOutput(0,n,cos(GetInput(0,n)*RAD));
			} 
			break;
		case TAN :
			for (int n=0; n<m_HostInfo->BUFSIZE; n++)
			{
				SetOutput(0,n,tan(GetInput(0,n)*RAD));
			}
			break;
                default: break;

	}
}

void TrigPlugin::ExecuteCommands()
{
}

void TrigPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version).Line();
	d.Value((int)AsSigned(m_Operator)).Separator(" ");
}

void TrigPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version;
	r.Value(version);
	int t;
	r.Value(t);
	AsSigned(m_Operator)=(OperatorType)t;
}
