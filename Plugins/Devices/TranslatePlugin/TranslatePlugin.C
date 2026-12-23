/*  SpiralSound
 *  Copyleft (C) 2003 Andy Preston <andy@clublinux.co.uk>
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

#include "TranslatePlugin.h"
#include "Finite.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"
#include <stdlib.h>
#include <algorithm>

using namespace std;
using namespace Spiral::Core;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new TranslatePlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

static const unsigned MidiPitchVersion = 3;

static float PassThrough (float i) {
      return i;
}

static float PitchToFrequency (float i) {
      return (i + 1.0f) * (MAX_FREQ / 2);
}

static float FrequencyToPitch (float i) {
      return (i / MAX_FREQ * 2) - 1.0f;
}

static float LegacyPitchToNoteNumber (float i) {
      float Freq = (i + 1.0f) * (MAX_FREQ / 2);
      float Dif, MinDif = 30000;
      int Match=0;
      for (int c=0; c<131; c++) {
          Dif = fabs (NoteTable[c] - Freq);
          if (Dif > MinDif) break;
          MinDif = Dif;
          Match = c;
      }
      return (float)Match;
}

static float PitchToMidiNote(float pitch)
{
	return NearestMidiNote(PitchToFrequency(pitch));
}

static float NoteNumberToPitch (float i) {
      const int note = Spiral::Core::IsFinite (i) ? int (std::max (0.0f, std::min (131.0f, i))) : 0;
      return (NoteTable[note] / MAX_FREQ * 2) - 1.0f;
}

///////////////////////////////////////////////////////

TranslatePlugin::TranslatePlugin ()
{
	const NumericPropertyValue MethodSet[] = {DefaultUnsigned(tr_Pass), DefaultUnsigned(tr_NoteToFreq),
		DefaultUnsigned(tr_FreqToNote), DefaultUnsigned(tr_NoteToVolt), DefaultUnsigned(tr_VoltToNote)};
	m_Method = SetProperty(Property::ForceUpdate|DefaultLinearFlags, 0, PropertySet(MethodSet, 5));
	RegisterSharedProperty(m_Method, "Method", "Method");
	{
		std::vector<std::string> none, args;
		m_AudioCH->RegisterCommand("SETMETHOD", SETMETHOD, none);
	}

	SetUnsigned(DeviceVersion, MidiPitchVersion);
    m_PluginInfo.Name = "Translate";
    m_PluginInfo.Width = 150;
    m_PluginInfo.Height = 60;
    m_PluginInfo.NumInputs = 1;
    m_PluginInfo.NumOutputs = 1;
    m_PluginInfo.PortTips.push_back ("Input");
    m_PluginInfo.PortTips.push_back ("Output");
}

void TranslatePlugin::Execute()
{
	typedef float (*Conversion)(float);
	static const Conversion methods[] = {PassThrough, PitchToFrequency, FrequencyToPitch, PitchToMidiNote,
		NoteNumberToPitch};

	const unsigned method = AsUnsigned(m_Method);
	Conversion convert = method <= tr_VoltToNote ? methods[method] : PassThrough;
	if (method == tr_NoteToVolt && AsUnsigned(DeviceVersion) < MidiPitchVersion)
		convert = LegacyPitchToNoteNumber;

	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
		SetOutput(0, n, convert(GetInput(0, n)));
}

void TranslatePlugin::Describe(Spiral::Core::Description &d) {
     d.Value(DeviceVersion).Line();
     d.Value(m_Method);
}

void TranslatePlugin::Apply(Spiral::Core::Description::Reader &r) {
     int version = 0;
     r.Value(version);
     SetUnsigned(DeviceVersion, version >= int(MidiPitchVersion) ? MidiPitchVersion : 2);
     r.Value(m_Method);
}

void TranslatePlugin::Migrate(Spiral::Core::Description &d)
{
	if (d.Keys().empty() || !d.Keys().front().empty() || d.Version() < 0 || d.Version() >= 2)
		return;

	int method = d.Field(1, "Method");
	if (method >= 0)
		d.SetValue(method, std::min(std::max(atoi(d.Values()[method].c_str()), (int)tr_Pass), (int)tr_VoltToNote));

	d.SetValue(0, 2);
}
