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
#include "PoshSamplerPlugin.h"
#include "Finite.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include "SpiralIcon.xpm"
#include "NoteTable.h"
#include "RiffWav.h"
#include "Folder.h"
#include <stdio.h>
#include <stdlib.h>
#include <sstream>
#include <cstring>
#include <climits>

using namespace std;
using namespace Spiral::Core;

static const int NOTETRIG = NUM_SAMPLES * 2 + 1;
static const int REC_INPUT = 16;
static const int FIRST_START_INPUT = 18;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new PoshSamplerPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

PoshSamplerPlugin::PoshSamplerPlugin() :
m_NamedSamples(0),
m_OlderSave(false),
m_RecordSlot(-1),
m_FirstBlock(false),
m_Loaded(0)
{
	for (int n = 0; n < NUM_SAMPLES; n++)
		m_InitialPitch[n] = 1.0f;
	m_PluginInfo.Name = "PoshSampler";
	m_PluginInfo.Width = 400;
	m_PluginInfo.Height = 215;
	m_PluginInfo.NumInputs = 21;
	m_PluginInfo.NumOutputs = 9;
	m_PluginInfo.PortTips.push_back ("Sample 1 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 1 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 2 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 2 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 3 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 3 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 4 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 4 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 5 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 5 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 6 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 6 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 7 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 7 Trigger");
	m_PluginInfo.PortTips.push_back ("Sample 8 Pitch");
	m_PluginInfo.PortTips.push_back ("Sample 8 Trigger");
	m_PluginInfo.PortTips.push_back ("Input");
	m_PluginInfo.PortTips.push_back ("Sample trigger pitch");
	m_PluginInfo.PortTips.push_back ("Sample 1 Start Pos");
	m_PluginInfo.PortTips.push_back ("Sample 2 Start Pos");
	m_PluginInfo.PortTips.push_back ("Sample 3 Start Pos");
	m_PluginInfo.PortTips.push_back ("Mixed Output");
	m_PluginInfo.PortTips.push_back ("Sample 1 Output");
	m_PluginInfo.PortTips.push_back ("Sample 2 Output");
	m_PluginInfo.PortTips.push_back ("Sample 3 Output");
	m_PluginInfo.PortTips.push_back ("Sample 4 Output");
	m_PluginInfo.PortTips.push_back ("Sample 5 Output");
	m_PluginInfo.PortTips.push_back ("Sample 6 Output");
	m_PluginInfo.PortTips.push_back ("Sample 7 Output");
	m_PluginInfo.PortTips.push_back ("Sample 8 Output");
	m_Samples = VectorProperty (Property::WriteOnly);

	for (int n=0; n<NUM_SAMPLES; n++)
		m_Samples.Adopt (NewSampleSettings (n));

	RegisterSharedProperty (m_Samples, "Samples", "Per-sample settings");
	{
		static const char *const names[SLOT_COUNT] = {
                "VOLUME", "PITCHMOD", "LOOP", "PINGPONG", "NOTE", "OCTAVE",
                "SAMPLEPOS", "PLAYSTART", "LOOPSTART", "LOOPEND", "RETRIG" };
		for (int n=0; n<NUM_SAMPLES; n++)
			for (int s = 0; s < SLOT_COUNT; s++)
			{
				char key[24], hint[40];
				snprintf (key, sizeof key, "%s%d", names[s], n);
				snprintf (hint, sizeof hint, "Sample %d %s", n + 1, names[s]);
				RegisterSharedProperty (*Slot (n, (SampleSlot)s), key, hint);
			}
	}

	for (int n = 0; n < NUM_SAMPLES; ++n)
	{
		char key[24];
		snprintf(key, sizeof key, "FILE%d", n);
		m_SourceFiles[n] = StringProperty(Property::ReadOnly, "");
		RegisterSharedProperty(m_SourceFiles[n], key, "Sample file");
		std::memset(m_FileText[n], 0, sizeof m_FileText[n]);
		m_AudioCH->RegisterString(key, m_FileText[n], ChannelHandler::OUTPUT);
		m_AudioCH->SetUsed(key, 1);
	}

	m_CurrentSample = UnsignedProperty (DefaultLinearFlags, 0, 0, NUM_SAMPLES - 1, 1, 1);
	RegisterSharedProperty (m_CurrentSample, "CurrentSample", "The sample shown");
	m_RecordingProp = ToggleProperty (Property::ReadOnly, false);
	RegisterSharedProperty (m_RecordingProp, "Recording", "Recording into the sample");

	for (int n = 0; n < NUM_SAMPLES; n++)
	{
		Sample* NewSample = new Sample;
		m_SampleVec.push_back (NewSample);
		SampleDesc* NewDesc = new SampleDesc;
		InitializeSampleDescription (NewDesc, n, n);
		m_SampleDescVec.push_back (NewDesc);
	}
	m_Version = 5;
	SetUnsigned(DeviceVersion, 5);
	m_Current = 0;
	m_AudioCH->Register ("Num", &m_GUIArgs.Num);
	m_AudioCH->Register ("Bool", &m_GUIArgs.Boole);
	m_AudioCH->Register ("Start", &m_GUIArgs.Start);
	m_AudioCH->Register ("End", &m_GUIArgs.End);
	m_AudioCH->Register ("LoopStart", &m_GUIArgs.LoopStart);
	m_AudioCH->RegisterData ("Name", ChannelHandler::INPUT, &m_GUIArgs.Name, sizeof (m_GUIArgs.Name));
	m_AudioCH->Register ("Loaded", &m_Loaded, ChannelHandler::OUTPUT);
	m_AudioCH->RegisterData ("SampleBuffer", ChannelHandler::OUTPUT_REQUEST, &m_SampleBuffer, TRANSBUF_SIZE);
	m_AudioCH->Register ("SampleSize", &m_SampleSize, ChannelHandler::OUTPUT_REQUEST);
	{
		std::vector<std::string> none, args;
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("AMP", AMP, args, "iii");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("COPY", COPY, args, "iii");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("CROP", CROP, args, "iii");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("CUT", CUT, args, "iii");
		m_AudioCH->RegisterCommand("GETSAMPLE", GETSAMPLE, none);
		m_AudioCH->RegisterFloatSnapshot("SAMPLEBUFFER", "GETSAMPLE", "SampleSize", "SampleBuffer", "Loaded");
		args.clear();
		args.push_back("Num");
		args.push_back("Name");
		m_AudioCH->RegisterCommand("LOAD", LOAD, args, "is");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("MIX", MIX, args, "iii");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("PASTE", PASTE, args, "iii");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("REV", REV, args, "iii");
		args.clear();
		args.push_back("Num");
		args.push_back("Name");
		m_AudioCH->RegisterCommand("SAVE", SAVE, args, "is");
		args.clear();
		args.push_back("Num");
		m_AudioCH->RegisterCommand("SETCURRENT", SETCURRENT, args, "i");
		args.clear();
		args.push_back("Num");
		args.push_back("Start");
		args.push_back("End");
		args.push_back("LoopStart");
		m_AudioCH->RegisterCommand("SETPLAYPOINTS", SETPLAYPOINTS, args, "iiii");
		args.clear();
		args.push_back("Bool");
		m_AudioCH->RegisterCommand("SETREC", SETREC, args, "i");
		args.clear();
		args.push_back("Num");
		args.push_back("Name");
		m_AudioCH->RegisterCommand("DRAW", DRAW, args, "is");
	}
}

PoshSamplerPlugin::~PoshSamplerPlugin() {
   for (vector<Sample*>::iterator i=m_SampleVec.begin(); i!=m_SampleVec.end(); i++)
       delete(*i);
   for (vector<SampleDesc*>::iterator i=m_SampleDescVec.begin(); i!=m_SampleDescVec.end(); i++)
       delete(*i);
}

PluginInfo &PoshSamplerPlugin::Initialise (const HostInfo *Host) {
           return SpiralPlugin::Initialise (Host);
}

void PoshSamplerPlugin::Reset()
{
	ResetPorts();
	for (int s = 0; s < NUM_SAMPLES; ++s)
	{
		SampleDesc &slot = *m_SampleDescVec[s];
		slot.Backwards = false;
		slot.Pitch = m_InitialPitch[s];
		const long length = GetSample(s)->GetLength();
		if (length > 0 && (GetLoopEnd(s) <= 0 || GetLoopEnd(s) >= length))
			SampleSigned(s, SLOT_LOOPEND) = length;
	}
}

struct PoshSamplerPlugin::PlaybackRange
{
	int first, end;
	bool loop, ping;

	double Fold(double position, bool &backwards) const
	{
		if (!std::isfinite(position))
			return -1;

		if (!ping)
		{
			backwards = false;
			if (loop && position >= end)
				position = first + std::fmod(position - first, end - first);
		}
		else if (position >= end - 1 || (backwards && position <= first))
		{
			// Reflect at the two playable frames, including any overshoot.
			const int span = end - 1 - first;
			if (!span)
			{
				backwards = false;
				return first;
			}
			const double period = 2.0 * span;
			const double phase = std::fmod(std::abs(position - first), period);
			backwards = phase >= span;
			position = first + (backwards ? period - phase : phase);
		}
		return position;
	}

	float Read(const Sample &sample, double position) const
	{
		if (!loop)
			return sample[static_cast<float>(position)];

		const int frame = static_cast<int>(position);
		const float fraction = position - frame;
		if (!fraction)
			return sample[frame];

		const float next = frame + 1 < end ? sample[frame + 1] : sample[first];
		return sample[frame] * (1 - fraction) + next * fraction;
	}
};

long PoshSamplerPlugin::TriggerStart(int slot, int frame)
{
	long start = SampleSigned(slot, SLOT_PLAYSTART);
	if (slot < 3 && InputExists(FIRST_START_INPUT + slot))
	{
		const float cv = GetInput(FIRST_START_INPUT + slot, frame);
		if (Spiral::Core::IsFinite(cv))
		{
			const double fraction = .5 * (1.0 + std::max(-1.f, std::min(1.f, cv)));
			const long begin = SampleSigned(slot, SLOT_LOOPSTART);
			const long end = SampleSigned(slot, SLOT_LOOPEND);
			start = static_cast<long>(begin + fraction * (static_cast<double>(end) - begin));
		}
	}

	return std::max(0L, start);
}

void PoshSamplerPlugin::Execute()
{
	for (int port = 0; port <= NUM_SAMPLES; ++port)
		GetOutputBuf(port)->Zero();

	float rateScale[NUM_SAMPLES];
	PlaybackRange ranges[NUM_SAMPLES] = {};
	for (int s = 0; s < NUM_SAMPLES; ++s)
	{
		SampleDesc &slot = *m_SampleDescVec[s];
		rateScale[s] = slot.SampleRate / (float)m_HostInfo->SAMPLERATE;
		const int length = GetSample(s)->GetLength();
		if (!length)
			continue;

		PlaybackRange &range = ranges[s];
		const long end = GetLoopEnd(s);
		range.end = end > 0 && end <= length ? end : length;
		range.first = std::max(0L, std::min(GetLoopStart(s), range.end - 1L));
		range.loop = GetLoop(s);
		range.ping = range.loop && GetPingPong(s);

		float &pos = SampleFloat(s, SLOT_SAMPLEPOS);
		if (pos >= 0)
			pos = range.Fold(pos, slot.Backwards);
	}

	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
	{
		const float notePitch = GetInputPitch(NOTETRIG, n);
		for (int s = 0; s < NUM_SAMPLES; ++s)
		{
			SampleDesc &slot = *m_SampleDescVec[s];
			float &pos = SampleFloat(s, SLOT_SAMPLEPOS);
			const long length = GetSample(s)->GetLength();
			const int note = SampleSigned(s, SLOT_NOTE);
			const float gate = GetInput(s * 2 + 1, n);
			const bool direct = gate > 0 && Spiral::Core::IsFinite(gate);
			const bool high = direct || (note >= 0 && note < 128 && feq(notePitch, NoteTable[note], .01f));
			const bool edge = high && slot.TriggerUp;
			slot.TriggerUp = !high;

			if (!length)
			{
				pos = -1;
				continue;
			}

			const PlaybackRange &range = ranges[s];
			const bool loop = range.loop;
			const long end = GetLoopEnd(s);
			const bool accept = GetReTrig(s) || pos == -1 || (!loop && (pos >= end || pos >= length));

			if (edge && accept)
			{
				pos = TriggerStart(s, n);
				slot.Velocity = direct ? gate : 1.f;
				slot.Backwards = false;
			}
			else if (!high && loop && accept)
				pos = -1;

			if (pos >= end || pos >= length)
			{
				if (!loop)
					pos = -1;
				else if (range.ping)
				{
					pos = std::min(range.end, int(length - 1));
					slot.Backwards = true;
				}
				else
					pos = range.first;
			}

			if (!Spiral::Core::IsFinite(pos))
				pos = -1;
			if (pos == -1)
				continue;
			if (pos < 0)
				pos = 0;
			else if (pos >= length)
				pos = length - 1;

			if (InputExists(s * 2))
				slot.Pitch = GetInputPitch(s * 2, n) / 440;
			const float value = range.Read(*GetSample(s), pos) * GetVolume(s);
			MixOutput(0, n, value * slot.Velocity);
			SetOutput(s + 1, n, value);
			const float step = ldexpf(slot.Pitch * rateScale[s], SampleSigned(s, SLOT_OCTAVE)) * GetPitch(s);

			if (Spiral::Core::IsFinite(step))
			{
				const float next = pos + (slot.Backwards ? -step : step);
				pos = range.Fold(next, slot.Backwards);
			}
		}
	}

	// record
	if (m_RecordSlot >= 0 && InputExists(REC_INPUT))
	{
		const int s = m_RecordSlot;
		if (m_FirstBlock)
		{
			m_FirstBlock = false;
			m_SampleVec[s]->Clear();
			m_Loads[s].Ask(""); // nor whatever is still loading
			SetSourceFile(s, "");
			AudioChanged(s);
		}
		// new sample
		if (m_SampleVec[s]->GetLength() == 0)
		{
			*m_SampleVec[s] =* GetInput (REC_INPUT);
			m_SampleDescVec[s]->SampleRate = m_HostInfo->SAMPLERATE;
			m_SampleDescVec[s]->Stereo = false;
			m_SampleDescVec[s]->Backwards = false;
			m_InitialPitch[s] = m_SampleDescVec[s]->Pitch = 1.0f;
			SampleSigned (s, SLOT_LOOPEND) = m_SampleVec[s]->GetLength();
		}
		else
		{
			m_SampleVec[s]->Add (*GetInput (REC_INPUT));
			SampleSigned (s, SLOT_LOOPEND) = m_SampleVec[s]->GetLength();
		}
	}
}

void PoshSamplerPlugin::ExecuteCommands() {
     if (m_AudioCH->IsCommandWaiting()) {
        switch (m_AudioCH->GetCommand()) {
          case LOAD:
             if (m_RecordSlot < 0 && CanLoad(m_GUIArgs.Num, m_GUIArgs.Name))
                 m_Loads[m_GUIArgs.Num].Ask(m_GUIArgs.Name);
             break;
          case SAVE:
             if (m_RecordSlot < 0)
                 SaveSample(m_GUIArgs.Num, m_GUIArgs.Name);
             break;
          case SETPLAYPOINTS:
          {
             const int slot = m_GUIArgs.Num;
             if (m_RecordSlot >= 0 || slot < 0 || slot >= NUM_SAMPLES)
                 break;

             const long length = GetSample(slot)->GetLength();
             const long end = std::min(length, m_GUIArgs.End);
             if (m_GUIArgs.Start < 0 || m_GUIArgs.LoopStart < 0 || m_GUIArgs.LoopStart > end)
                 break;

             SampleSigned(slot, SLOT_PLAYSTART) = std::min(m_GUIArgs.Start, std::max(0L, length - 1));
             SampleSigned(slot, SLOT_LOOPSTART) = m_GUIArgs.LoopStart;
             SampleSigned(slot, SLOT_LOOPEND) = end;
             break;
          }
          case SETREC:
             if (!m_GUIArgs.Boole)
                m_RecordSlot = -1;
             else if (m_RecordSlot < 0 && AsUnsigned(m_CurrentSample) < NUM_SAMPLES)
             {
                m_RecordSlot = AsUnsigned(m_CurrentSample);
                m_FirstBlock = true;
             }
             break;
          case CUT:
          case COPY:
          case PASTE:
          case MIX:
          case CROP:
          case REV:
          case AMP:
             Edit(m_AudioCH->GetCommand(), m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case DRAW:
             Draw (m_GUIArgs.Num, m_GUIArgs.Name);
             break;
          case SETCURRENT:
             if (m_GUIArgs.Num < 0 || m_GUIArgs.Num >= NUM_SAMPLES)
                 break;
             m_Current = m_GUIArgs.Num;
             AsUnsigned (m_CurrentSample) = m_Current;
             break;
          case GETSAMPLE:
             m_Current = AsUnsigned(m_CurrentSample);
             if (m_Current < 0 || m_Current >= NUM_SAMPLES)
                 break;
             // it's finished with whatever it was copying before
             for (int n=0; n<NUM_SAMPLES; n++) m_Loads[n].Free ();
             m_AudioCH->SetupBulkTransfer ((void*)m_SampleVec[m_Current]->GetBuffer());
             m_SampleSize = m_SampleVec[m_Current]->GetLength();
             break;
        }
     }

     for (int n = 0; n < NUM_SAMPLES; ++n)
         if (TakeSample(n))
             AudioChanged(n);

     m_Current = AsUnsigned (m_CurrentSample);
     AsBoolean (m_RecordingProp) = m_RecordSlot >= 0;
}


VectorProperty *PoshSamplerPlugin::NewSampleSettings (int Note)
{
	VectorProperty *s = new VectorProperty (Property::WriteOnly);

	s->Adopt (new FloatProperty  (DefaultLinearFlags, 1.0f, 0.0f, 2.0f, 0.001f, 0.1f));
	s->Adopt (new FloatProperty  (DefaultLinearFlags, 1.0f, 0.0f, 10.0f, 0.001f, 0.1f));
	s->Adopt (new ToggleProperty (Property::WriteOnly, false));
	s->Adopt (new ToggleProperty (Property::WriteOnly, false));
	s->Adopt (new SignedProperty (DefaultLinearFlags, Note, 0, 131, 1, 1));
	s->Adopt (new SignedProperty (DefaultLinearFlags, 0, -6, 6, 1, 1));

	s->Adopt (new FloatProperty  (Property::ReadOnly, -1, -1, INT_MAX, 1, 1));
	s->Adopt (new SignedProperty (Property::ReadOnly, 0, 0, INT_MAX, 1, 1));
	s->Adopt (new SignedProperty (Property::ReadOnly, 0, 0, INT_MAX, 1, 1));
	s->Adopt (new SignedProperty (Property::ReadOnly, INT_MAX, 0, INT_MAX, 1, 1));
	s->Adopt (new ToggleProperty (Property::WriteOnly, true));

	return s;
}

void PoshSamplerPlugin::InitializeSampleDescription (SampleDesc* NewDesc, int num, int Note) {
       if (NewDesc) {
          NewDesc->Velocity = 1.0f;
          NewDesc->Pitch = 1.0f;
          NewDesc->TriggerUp = true;
          NewDesc->Backwards = false;
          NewDesc->SampleRate = 44100;
          NewDesc->Stereo = false;
       }
}

Sample *PoshSamplerPlugin::VoiceOutput(unsigned port, unsigned voice)
{
	return voice || port > NUM_SAMPLES ? NULL : GetOutputBuf(port);
}

void PoshSamplerPlugin::Describe(Spiral::Core::Description &d) {
	d.Value(DeviceVersion).Separator(" ");
	if (!d.PositionalText())
	{
		for (int n=0; n<NUM_SAMPLES; ++n)
			for (int field=0; field<SLOT_COUNT; ++field)
				Slot(n, (SampleSlot)field)->Describe(d);
		return;
	}

	for (int n = 0; n < NUM_SAMPLES; n++)
	{
		d.Value(SlotFloat (n, SLOT_VOLUME)).Separator(" ")
		    .Value(SlotFloat (n, SLOT_PITCHMOD)).Separator(" ")
		    .Value(SlotBool (n, SLOT_LOOP)).Separator(" ")
		    .Value(SlotBool (n, SLOT_PINGPONG)).Separator(" ")
		    .Value(SlotSigned (n, SLOT_NOTE)).Separator(" ")
		    .Value(SlotSigned (n, SLOT_OCTAVE)).Separator(" ")
		    .Value(SlotFloat (n, SLOT_SAMPLEPOS)).Separator(" ")
		    .Value(SlotSigned (n, SLOT_PLAYSTART)).Separator(" ")
		    .Value(SlotSigned (n, SLOT_LOOPSTART)).Separator(" ")
		    .Value(SlotSigned (n, SLOT_LOOPEND)).Separator(" ")
		    .Value(SlotSigned (n, SLOT_NOTE)).Separator(" ")
		    .Value(SlotBool (n, SLOT_RETRIG)).Separator(" ");
	}
}

void PoshSamplerPlugin::Migrate(Spiral::Core::Description &d) {
     static const long SAMPLER_ID = 16;
     if (d.SavedAs() != SAMPLER_ID)
        return;

     const vector<string> v = d.Values();
     int version = v.empty() ? 0 : atoi(v[0].c_str());
     size_t perSample = (version > 1) ? 5 : 4;
     Description posh;

     if (v.size() == 1 + NUM_SAMPLES * perSample)
	 {
        posh.Value(2);
        for (int n = 0; n < NUM_SAMPLES; n++) {
            const string *slot = &v[1 + n * perSample];
            string path = slot[perSample == 5 ? 3 : 2];
            const string &note = slot[perSample - 1];

            if (path == "None")
               path = "";
            posh.Value(slot[0])
                .Value(slot[1])
                .Value(0).Value(0)
                .Value(note)
                .Value(0)
                .Value(-1)
                .Value(0).Value(0).Value(0)
                .Value(note)
                .Value((int)path.size())
                .Value(path);
        }
     }

     d = posh;
}

void PoshSamplerPlugin::Apply(Spiral::Core::Description::Reader &r) {
     int version = 0;
     r.Value(version);
	m_OlderSave = version < 5;
	m_NamedSamples = 0;

	for (int n=0; n<NUM_SAMPLES; n++) {
		if (r.Named())
		{
			for (int field=0; field<SLOT_COUNT; ++field)
				if (!Slot(n, (SampleSlot)field)->Restore(r) || r.Failed())
					return;
		}
		else r.Value(SlotFloat (n, SLOT_VOLUME))
			    .Value(SlotFloat (n, SLOT_PITCHMOD))
			    .Value(SlotBool (n, SLOT_LOOP))
			    .Value(SlotBool (n, SLOT_PINGPONG))
			    .Value(SlotSigned (n, SLOT_NOTE))
			    .Value(SlotSigned (n, SLOT_OCTAVE))
			    .Value(SlotFloat (n, SLOT_SAMPLEPOS))
			    .Value(SlotSigned (n, SLOT_PLAYSTART))
			    .Value(SlotSigned (n, SLOT_LOOPSTART))
			    .Value(SlotSigned (n, SLOT_LOOPEND))
			    .Value(SlotSigned (n, SLOT_NOTE));
		SampleSigned (n, SLOT_NOTE) = std::max(0L, std::min(131L, (long)SampleSigned (n, SLOT_NOTE)));
         if (version < 3 && !r.Named()) {
            int size;
            std::string Buf;
            r.Value(size);
            r.Value(Buf);

			if (size > 0 && Buf.size() == (size_t)size)
			{
				RestoreSample(n, Buf);
			}
         }

         if (version <= 3)
			SampleBool(n, SLOT_RETRIG) = true;
		else if (!r.Named())
			r.Value(SlotBool(n, SLOT_RETRIG));
		const int file = r.Find(std::string("FILE") + char('0' + n));
		std::string path;

		if (file >= 0 && r.At(file, path))
		{
			m_NamedSamples |= 1u << n;
			if (path.empty())
			{
				m_SampleVec[n]->Allocate(0);
				SetSourceFile(n, path);
			}
			else
				RestoreSample(n, path);
		}
	}
}

void PoshSamplerPlugin::SetSourceFile(int slot, const string &path)
{
    m_SourceFiles[slot].Value = path;
    std::memcpy(m_FileText[slot], path.c_str(), path.size() + 1);
    m_AudioCH->SetUsed(m_SourceFiles[slot].GetLabel(), (int)path.size() + 1);
}

bool PoshSamplerPlugin::CanLoad(int slot, const string &path) const
{
	return slot >= 0 && slot < NUM_SAMPLES && path.size() < sizeof m_FileText[slot];
}

bool PoshSamplerPlugin::LoadSample (int n, const string &Name) {
	if (!CanLoad(n, Name))
		return false;

	m_Loads[n].Ask(Name.c_str());
	m_Loads[n].Wait();
	return TakeSample(n);
}

bool PoshSamplerPlugin::TakeSample (int n) {
	SampleLoad &load = m_Loads[n];
	if (load.Arrived() && load.IsOpen() && load.GetSize() > 0)
	{
		load.Swap(*m_SampleVec[n]);
		++m_Loaded;
		SetSourceFile(n, load.GetFilename());
		// andy preston - if this is not commented out, when we load a patch this overwrites the
		//                loaded data with the defaults
		// InitializeSampleDescription (m_SampleDescVec[n], n, n);
		m_SampleDescVec[n]->Backwards = false;
		m_SampleDescVec[n]->SampleRate = load.GetSamplerate();
		m_SampleDescVec[n]->Stereo = load.IsStereo();
		m_InitialPitch[n] = 1.0f;
		m_SampleDescVec[n]->Pitch = m_InitialPitch[n];
		SampleSigned (n, SLOT_LOOPEND) = m_SampleVec[n]->GetLength();

		return true;
	}
	return false;
}

void PoshSamplerPlugin::SaveSample(int n, const string &Name)
{
	if (n < 0 || n >= NUM_SAMPLES || Name.size() >= sizeof m_FileText[n] || !m_SampleVec[n]->GetLength())
		return;

	WavFile Wav;
	Wav.SetSamplerate(m_SampleDescVec[n]->SampleRate);

	if (Wav.Open(Name, WavFile::WRITE, WavFile::MONO) && Wav.Save(*m_SampleVec[n]) && Wav.Close())
		SetSourceFile(n, Name);
}

void PoshSamplerPlugin::AudioChanged(int slot)
{
	SampleFloat(slot, SLOT_SAMPLEPOS) = -1;
	SampleSigned(slot, SLOT_PLAYSTART) = SampleSigned(slot, SLOT_LOOPSTART) = 0;
	SampleSigned(slot, SLOT_LOOPEND) = GetSample(slot)->GetLength();
	m_SampleDescVec[slot]->TriggerUp = true;
	m_SampleDescVec[slot]->Backwards = false;
}

void PoshSamplerPlugin::Edit(char action, int slot, long start, long end)
{
	if (slot < 0 || slot >= NUM_SAMPLES || m_RecordSlot >= 0)
		return;

	Sample &sample = *GetSample(slot);
	const int length = sample.GetLength();
	const int first = std::max(0L, std::min<long>(std::min(start, end), length));
	const int last = std::max(0L, std::min<long>(std::max(start, end), length));
	const int count = last - first;

	if (!count && action != PASTE && action != MIX && action != AMP)
		return;
	if (action == COPY || action == CUT)
	{
		m_CopyBuffer.Allocate(count);
		for (int i = 0; i < count; ++i)
			m_CopyBuffer.Set(i, sample[first + i]);

		if (action == COPY)
			return;
	}

	const int copied = m_CopyBuffer.GetLength();
	if ((action == PASTE || action == MIX) && !copied)
		return;

	if (action == REV)
		std::reverse(sample.GetNonConstBuffer() + first, sample.GetNonConstBuffer() + last);
	else if (action == MIX)
	{
		for (int i = 0; i < copied && i < length - first; ++i)
			sample.Set(first + i, sample[first + i] + m_CopyBuffer[i]);
}
	else if (action == AMP)
{
	const float gain = GetVolume(slot);
		for (int i =0; i < length; ++i)
			sample.Set(i, sample[i] * gain);
	}
	else
	{
		if (action == PASTE && copied > INT_MAX - length)
			return;

		const int size = action == CROP ? count : action == CUT ? length - count : length + copied;
		Sample result(size);
		int out = 0;
	if (action != CROP)
			for (int i = 0; i < first; ++i)
				result.Set(out++, sample[i]);
	if (action == PASTE)
			for (int i = 0; i < copied; ++i)
				result.Set(out++, m_CopyBuffer[i]);

		for (int i = action == CUT ? last : first; i < (action == CROP ? last : length); ++i)
			result.Set(out++, sample[i]);

		if (size)
			sample = result;
		else
		{
			sample.Clear();
			SetSourceFile(slot, "");
		}
	}

	AudioChanged(slot);
}

void PoshSamplerPlugin::Draw(int n, const char *stroke)
{
	if (n < 0 || n >= NUM_SAMPLES || m_RecordSlot >= 0)
		return;

	std::istringstream in(stroke);
	std::vector<std::pair<long, float> > points;
	long place;
	float value;

	while (in >> place)
	{
		if (!(in >> value) || place < 0 || place >= m_SampleVec[n]->GetLength()
			|| !(value >= -1 && value <= 1))
			return;

		points.push_back(std::make_pair(place, value));
	}

	if (!in.eof() || points.empty())
		return;

	for (size_t i = 0; i < points.size(); i++)
		m_SampleVec[n]->Set(points[i].first, points[i].second);
	AudioChanged(n);
}

bool PoshSamplerPlugin::SaveExternalFiles (const string &Dir) {
	for (int n = 0; n < NUM_SAMPLES; n++)
	{
		// if it's not empty
		if (m_SampleVec[n]->GetLength() != 0)
		{
			ostringstream temp;
			temp << Dir << "PoshSampler" << GetID() << "_" << n << ".wav";
			if (!WavFile::SaveSampleAsset(temp.str(), m_SourceFiles[n].Value, *m_SampleVec[n],
			        m_SampleDescVec[n]->SampleRate))
				return false;
		}
	}
	return true;
}

void PoshSamplerPlugin::RestoreSample(int slot, const string &file)
{
	const long end = GetLoopEnd(slot);
	if (!LoadSample(slot, file))
		return;

	const long length = GetSample(slot)->GetLength();
	if (length > 0 && end > 0 && end < length && !(m_OlderSave && end == length - 1))
		SampleSigned(slot, SLOT_LOOPEND) = end;
	else if (length > 0)
		SampleSigned(slot, SLOT_LOOPEND) = length;
}

void PoshSamplerPlugin::LoadExternalFiles(const string &Dir, int withID) {
	int UseID = (withID==-1) ? GetID() : withID;
	for (int n = 0; n < NUM_SAMPLES; n++)
	{
		ostringstream temp;
		if (m_NamedSamples & (1u << n))
			continue;

		temp << Dir << "PoshSampler" << UseID << "_" << n << ".wav";
		if (GetLoopEnd(n) == INT_MAX && !Spumoni::Path::IsFile(temp.str()))
			continue;
		RestoreSample(n, temp.str());
	}

	m_OlderSave = false;
}
