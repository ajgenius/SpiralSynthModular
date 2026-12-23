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
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include "LogicPlugin.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"

using namespace std;
using namespace Spiral::Core;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new LogicPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

LogicPlugin::LogicPlugin()
{
	const NamedPropertyValue OperatorTypes[] =
	{
		{"AND", DefaultUnsigned(AND)},
		{"OR", DefaultUnsigned(OR)},
		{"NOT", DefaultUnsigned(NOT)},
		{"NAND", DefaultUnsigned(NAND)},
		{"NOR", DefaultUnsigned(NOR)},
		{"XOR", DefaultUnsigned(XOR)},
		{"XNOR", DefaultUnsigned(XNOR)}
	};

	m_Operator = SetProperty(Property::WriteOnly, 0,
		NamedPropertySet(OperatorTypes, sizeof(OperatorTypes) / sizeof(OperatorTypes[0])));
	RegisterSharedProperty(m_Operator, "Operator", "Operator");
        m_Version = 3;
        m_PluginInfo.Name="Logic";
	m_PluginInfo.Width=80;
	m_PluginInfo.Height=140;

	m_Inputs = UnsignedProperty(DefaultLinearFlags | Property::ForceUpdate, 2, 2, 256, 1, 1);
	RegisterSharedProperty(m_Inputs, "Inputs", "Inputs");
	{
		std::vector<std::string> none, args;
		m_AudioCH->RegisterCommand("SETINPUTS", SETINPUTS, none);
	}

	SetUnsigned(DeviceVersion, 3);
	m_PluginInfo.NumOutputs = 1;
	UpdateInputs();
}

LogicPlugin::~LogicPlugin()
{
}

PluginInfo &LogicPlugin::Initialise(const HostInfo *Host)
{
	return SpiralPlugin::Initialise(Host);
}

void LogicPlugin::Execute (void) {
    float Freq=0, OldFreq=0;
    for (int n=0; n<m_HostInfo->BUFSIZE; n++) {
        switch (AsUnsigned(m_Operator))
		{
          case NOT: // Only Uses Input 1
               if (GetInput(0,n)>0) SetOutput(0,n,-1.0f);
               else SetOutput(0,n,1.0f);
               break;
          case XOR: // Only uses inputs 1 and 2
               if ((GetInput(0,n)>0 || GetInput(1,n)>0) && !(GetInput(0,n)>0 && GetInput(1,n)>0))
                  SetOutput(0,n,1.0f);
               else SetOutput(0,n,-1.0f);
               break;
          case XNOR: // Only uses inputs 1 and 2
               if ((GetInput(0,n)>0 && GetInput(1,n)>0) || (!(GetInput(0,n)>0) && !(GetInput(1,n)>0)))
                  SetOutput(0,n,1.0f);
               else SetOutput(0,n,-1.0f);
               break;
          default: // Uses all available inputs
               int true_val, give_up;
               switch (AsUnsigned(m_Operator))
			   {
                      case AND:  true_val =  1; give_up = -1; break;
                      case OR:   true_val =  1; give_up =  1; break;
                      case NAND: true_val = -1; give_up =  1; break;
                      case NOR : true_val = -1; give_up = -1; break;
                      default:   true_val =  0; give_up =  0; break;
               }
               int result = 0;
               for (int i=0; i<m_PluginInfo.NumInputs; i++) {
                   if (GetInput (i, n) > 0) result = true_val; else result = -true_val;
                   if (result == give_up) break;
               }
               SetOutput (0, n, (float)result);
               break;
        }
    }
}

void LogicPlugin::ExecuteCommands()
{
	if (AsUnsigned(m_Inputs) != (unsigned)m_PluginInfo.NumInputs)
		UpdateInputs();
}

int LogicPlugin::MovedInput(int port) const
{
	return port < m_PluginInfo.NumInputs ? port : -1;
}

void LogicPlugin::UpdateInputs()
{
	m_Inputs.Clamp();
	const int count = AsUnsigned(m_Inputs);
	const int previous = m_PluginInfo.NumInputs;

	if (count == previous)
		return;

	m_PluginInfo.NumInputs = count;
	m_PluginInfo.PortTips.resize(std::min(previous, count));
	for (int port = previous; port < count; ++port)
	{
		char label[32];
		snprintf(label, sizeof(label), "Input %d", port + 1);
		m_PluginInfo.PortTips.push_back(label);
	}
	m_PluginInfo.PortTips.push_back("Output");
	if (!m_HostInfo)
		return;

	for (int port = previous; port < count; ++port)
		AddInput();
	m_PluginInfo.PortTypes.resize(count + 1, Sample::AUDIO);
	UpdatePluginInfoWithHost();
	for (int port = count; port < previous; ++port)
		RemoveInput();
}

void LogicPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(DeviceVersion).Separator(" ").Value(m_Inputs).Separator(" ").Value(m_Operator);
}

void LogicPlugin::Migrate(Spiral::Core::Description &d)
{
	if (d.Version() == 1 && d.Values().size() == 3)
		d.SetValue(0, 2);

	if (d.Version() != 2)
		return;

	int inputs = d.Field(1, "Inputs");
	if (inputs >= 0)
		d.SetValue(inputs, std::min(std::max(atoi(d.Values()[inputs].c_str()), (int)m_Inputs.Min.AsUnsigned),
							   (int)m_Inputs.Max.AsUnsigned));
	int op = d.Field(2, "Operator");

	if (op >= 0)
		d.SetValue(op, std::min(std::max(atoi(d.Values()[op].c_str()), (int)NONE), (int)XNOR));

	d.SetValue(0, 3);
}

void LogicPlugin::Apply(Spiral::Core::Description::Reader &r) {
  int version, datum;
  r.Value(version);
  switch (version) {
    case 1:
      r.Value(datum); // Version 1 saved a constant that is not used now
      AsUnsigned(m_Inputs) = 2;
      UpdateInputs();
      break;
    case 3:
      r.Value(m_Inputs);
      UpdateInputs();
      r.Value(m_Operator);
      break;
  }
}
