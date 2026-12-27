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
#include "SeqSelectorPlugin.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"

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

SpiralPlugin* SpiralPlugin_CreateInstance()
{
	return new SeqSelectorPlugin;
}

int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_DEVICE;
}


const char** SpiralPlugin_GetIcon()
{
	return SpiralIcon_xpm;
}

int SpiralPlugin_GetID()
{
	return 0x0015;
}

string SpiralPlugin_GetName()
{
	return "SeqSelector";
}

string SpiralPlugin_GetGroupName()
{
	return "Sequencing";
}
}

///////////////////////////////////////////////////////

VectorProperty *SeqSelectorPlugin::NewLine()
{
	VectorProperty *Line = new VectorProperty(Property::WriteOnly);

	for (int n=0; n<NUM_VALUES; n++)
		Line->Add(new SignedProperty(DefaultLinearFlags, 0, -1, 131, 1, 1));

	return Line;
}

SeqSelectorPlugin::SeqSelectorPlugin()
{
	m_Lines = VectorProperty(Property::WriteOnly);
	RegisterSharedProperty(m_Lines, "Lines", "The sequence, line by line");

	m_PluginInfo.Name="SeqSelector";
	m_PluginInfo.Width=300;
	m_PluginInfo.Height=200;
	m_PluginInfo.NumInputs=1;
	m_PluginInfo.NumOutputs=8;
	m_PluginInfo.PortTips.push_back("Trigger");	
	m_PluginInfo.PortTips.push_back("CV One");	
	m_PluginInfo.PortTips.push_back("CV Two");	
	m_PluginInfo.PortTips.push_back("CV Three");	
	m_PluginInfo.PortTips.push_back("CV Four");	
	m_PluginInfo.PortTips.push_back("CV Five");	
	m_PluginInfo.PortTips.push_back("CV Six");	
	m_PluginInfo.PortTips.push_back("CV Seven");	
	m_PluginInfo.PortTips.push_back("CV Eight");	

	m_Pos=m_Begin=m_End=0;
	m_Triggered=false;

	SetString(DeviceName, "SeqSelector");
	SetUnsigned(DeviceVersion, 1);

	m_UseRange=false;

	m_AudioCH->Register("Num",&m_GUIArgs.Num);
	m_AudioCH->Register("Line",&m_GUIArgs.Line);
	m_AudioCH->Register("Val",&m_GUIArgs.Val);
	m_AudioCH->Register("Pos",(int*)&m_Pos,ChannelHandler::OUTPUT);
}

SeqSelectorPlugin::~SeqSelectorPlugin()
{
}

PluginInfo &SeqSelectorPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);
}



void SeqSelectorPlugin::Reset()
{
	ResetPorts();
	m_Pos=m_Begin=m_End=0;
	m_Triggered=false;
	m_UseRange=false;
}

void SeqSelectorPlugin::Execute()
{
	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		// Sends momentary spike of value when triggered, 
		// works on the note off, rather than the first
		// detection of a trigger value
		if (GetInput(0,n)>0.1)
		{
			m_Triggered=true;
		}
		else
		{			
			if (m_Triggered==true && m_Lines.size()>0)			
			{								
				m_Pos++;
				
				if (m_UseRange && (m_Pos>=m_End || m_Pos>=m_Lines.size()))
					m_Pos=m_Begin;
				if (m_Pos >= m_Lines.size())
					m_Pos = 0;

				for(int i=0; i<8; i++)
				{
					const int value = LineValue(m_Pos, i);
					SetOutputPitch(i,n,value < 0 || value > 131 ? -1 : NoteTable[value]);
				}
			}					
			else
			{
				for(int i=0; i<8; i++)
				{
					// zero frequency
					SetOutputPitch(i,n,-1);		
				}
			}
			
			m_Triggered=false;						
		}		
	}
}

void SeqSelectorPlugin::ExecuteCommands()
{
	if (m_AudioCH->IsCommandWaiting())
	{
		switch (m_AudioCH->GetCommand())
		{
			case SET_BEGIN : m_Begin=m_GUIArgs.Line; break;
			case SET_END   : m_End=m_GUIArgs.Line; break;
			case RANGE     : m_UseRange=m_GUIArgs.Val; break;
			case ADD_LINE  :
				{
					VectorProperty *Added = NewLine();
					if (m_Lines.size())
					{
						for (int n = 0; n < NUM_VALUES; n++)
							((SignedProperty *)(*Added)[n])->Value.AsSigned = LineValue(m_Lines.size() - 1, n);
					}
					else
					{
						for (int n = 0; n < NUM_VALUES; n++)
							((SignedProperty *)(*Added)[n])->Value.AsSigned = 0;
					}

					m_Lines.Add(Added);
				} break;
			case REM_LINE  :
				if (m_Lines.size())
					m_Lines.RemoveLast();
				break;
			case SET_VAL   :
				if (m_GUIArgs.Line>=0 && (unsigned)m_GUIArgs.Line<m_Lines.size() &&
				    m_GUIArgs.Num>=0 && m_GUIArgs.Num<NUM_VALUES)
					SetLineValue(m_GUIArgs.Line, m_GUIArgs.Num, m_GUIArgs.Val);
				break;
			default: break;
		}
	}
}

void SeqSelectorPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(m_Version).Separator(" ");
	d.Value(m_Lines.size()).Separator(" ");

	for (UnsignedType line=0; line<m_Lines.size(); line++)
	{
		for (int n=0; n<NUM_VALUES; n++)
		{
			d.Value(LineValue(line, n)).Separator(" ");
		}
	}
}

void SeqSelectorPlugin::Apply(Spiral::Core::Description::Reader &r)
{	
	int version;
	r.Value(version);

	int Num;
	r.Value(Num);

	for (int i=0; i<Num && r.More(); i++)
	{
		m_Lines.Add(NewLine());
		for (int n=0; n<NUM_VALUES; n++)
		{
			r.Value(((SignedProperty *)(*(VectorProperty *)m_Lines[i])[n])->Value.AsSigned);
		}
	}	
}
