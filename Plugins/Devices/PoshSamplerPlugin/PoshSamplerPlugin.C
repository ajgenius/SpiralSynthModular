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

using namespace std;
using namespace Spiral::Core;

static const int NOTETRIG = NUM_SAMPLES * 2 + 1;
static const int REC_INPUT = 16;
static const int S1_INPUT = 18;
static const int S3_INPUT = 20;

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
m_RecordSlot(-1),
m_FirstBlock(false),
m_CurrentPlayPos(0),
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
		m_Samples.Add (NewSampleSettings (n));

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
	m_Version = 4;
	SetUnsigned(DeviceVersion, 4);
	m_Current = 0;
	m_AudioCH->Register ("Num", &m_GUIArgs.Num);
	m_AudioCH->Register ("Value", &m_GUIArgs.Value);
	m_AudioCH->Register ("Bool", &m_GUIArgs.Boole);
	m_AudioCH->Register ("Int", &m_GUIArgs.Int);
	m_AudioCH->Register ("Start", &m_GUIArgs.Start);
	m_AudioCH->Register ("End", &m_GUIArgs.End);
	m_AudioCH->Register ("LoopStart", &m_GUIArgs.LoopStart);
	m_AudioCH->RegisterData ("Name", ChannelHandler::INPUT, &m_GUIArgs.Name, sizeof (m_GUIArgs.Name));
	m_AudioCH->Register ("PlayPos", &m_CurrentPlayPos, ChannelHandler::OUTPUT);
	m_AudioCH->Register ("Loaded", &m_Loaded, ChannelHandler::OUTPUT);
	m_AudioCH->RegisterData ("SampleBuffer", ChannelHandler::OUTPUT_REQUEST, &m_SampleBuffer, TRANSBUF_SIZE);
	m_AudioCH->Register ("SampleSize", &m_SampleSize, ChannelHandler::OUTPUT_REQUEST);
	m_AudioCH->Register ("BoolEcho", &m_GUIArgs.BoolEcho, ChannelHandler::OUTPUT);
	m_AudioCH->Register ("ValEcho", &m_GUIArgs.ValEcho, ChannelHandler::OUTPUT);
	m_AudioCH->Register ("IntEcho", &m_GUIArgs.IntEcho, ChannelHandler::OUTPUT);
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
		slot.Pitch = m_InitialPitch[s] * slot.SampleRate / (float)m_HostInfo->SAMPLERATE;
		const long length = GetSample(s)->GetLength();
		if (length > 0 && (GetLoopEnd(s) <= 0 || GetLoopEnd(s) >= length))
			SampleSigned(s, SLOT_LOOPEND) = length - 1;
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

void PoshSamplerPlugin::UpdateTrigger(int s, int frame, float notePitch, const PlaybackRange &range)
{
	SampleDesc &slot = *m_SampleDescVec[s];
	const int note = GetNote(s);
	const float trigger = GetInput(s * 2 + 1, frame);
	const bool matches = note >= 0 && note < int(sizeof NoteTable / sizeof *NoteTable) &&
	                     feq(notePitch, NoteTable[note], 0.01f);
	if (!(trigger > 0 || matches))
	{
		slot.TriggerUp = true;
		if (range.loop)
		{
			slot.Position = -1;
			slot.Backwards = false;
		}
		return;
	}

	if (!slot.TriggerUp)
		return;

	const int input = S1_INPUT + s;
	if (input <= S3_INPUT && InputExists(input))
	{
		const float cv = GetInput(input, frame);
		if (std::isfinite(cv))
		{
			const double fraction = std::max(0.0, std::min(1.0, cv * 0.5 + 0.5));
			const int offset = fraction * (range.end - range.first);
			SampleSigned(s, SLOT_PLAYSTART) = range.first + offset;
		}
	}

	slot.Position = std::max(0L, GetPlayStart(s));
	slot.Backwards = false;
	if (range.loop && slot.Position >= range.end)
	{
		// A +1 start CV selects the end marker, even when it equals the file length.
		slot.Backwards = range.ping;
		slot.Position = range.ping ? std::min(range.end, GetSample(s)->GetLength() - 1)
		                           : range.first;
	}

	slot.TriggerUp = false;
	slot.Velocity = trigger;
}

void PoshSamplerPlugin::Execute()
{
	for (int s = 0; s < NUM_SAMPLES + 1; ++s)
		GetOutputBuf(s)->Zero();

	PlaybackRange ranges[NUM_SAMPLES] = {};
	for (int s = 0; s < NUM_SAMPLES; ++s)
	{
		const int length = GetSample(s)->GetLength();
		if (!length)
			continue;

		SampleDesc &slot = *m_SampleDescVec[s];
		slot.Position = SampleFloat(s, SLOT_SAMPLEPOS);
		if (!std::isfinite(slot.Position) || slot.Position < 0)
		{
			slot.Position = -1;
			slot.Backwards = false;
		}

		PlaybackRange &range = ranges[s];
		const long end = GetLoopEnd(s);
		range.end = end > 0 && end <= length ? end : length;
		range.first = std::max(0L, std::min(GetLoopStart(s), range.end - 1L));
		range.loop = GetLoop(s);
		range.ping = range.loop && GetPingPong(s);
		if (slot.Position >= 0)
			slot.Position = range.Fold(slot.Position, slot.Backwards);
	}

	for (int n = 0; n < m_HostInfo->BUFSIZE; ++n)
	{
		const float notePitch = GetInputPitch(NOTETRIG, n);
		for (int s = 0; s < NUM_SAMPLES; ++s)
		{
			const PlaybackRange &range = ranges[s];
			if (!range.end)
				continue;

			SampleDesc &slot = *m_SampleDescVec[s];
			float &position = slot.Position;

			if (GetReTrig(s) || position == -1)
				UpdateTrigger(s, n, notePitch, range);

			// With Retrig off, check the gate before marking the one-shot idle.
			if (!range.loop && position >= range.end)
				position = -1;
			if (position < 0 || position >= GetSample(s)->GetLength())
				continue;

			if (InputExists(s * 2))
			{
				slot.Pitch = GetInputPitch(s * 2, n) / 440;
				slot.Pitch *= slot.SampleRate / (float)m_HostInfo->SAMPLERATE;
			}

			const float sample = range.Read(*GetSample(s), position) * GetVolume(s);
			MixOutput(0, n, sample * slot.Velocity);
			SetOutput(s + 1, n, sample);

			const int octave = SampleSigned(s, SLOT_OCTAVE);
			const float pitch = octave ? std::ldexp(slot.Pitch, octave) : slot.Pitch;
			const float scale = GetPitch(s);
			const float step = pitch * scale;
			if (step < 0 || !std::isfinite(step))
			{
				position = -1;
				continue;
			}

			// Keep the one-shot multiply and add together for the original rounding.
			const float next = range.loop ? position + (slot.Backwards ? -step : step)
			                              : position + pitch * scale;
			position = range.Fold(next, slot.Backwards);
		}
	}
	for (int s = 0; s < NUM_SAMPLES; ++s)
		if (ranges[s].end)
			SampleFloat(s, SLOT_SAMPLEPOS) = m_SampleDescVec[s]->Position;

	// record
	if (m_RecordSlot >= 0 && InputExists(REC_INPUT))
	{
		const int s = m_RecordSlot;
		if (m_FirstBlock)
		{
			m_FirstBlock = false;
			m_SampleVec[s]->Clear();
			m_Loads[s].Ask(""); // nor whatever is still loading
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

	if (SampleFloat(m_Current, SLOT_SAMPLEPOS) >= 0)
	{
		m_CurrentPlayPos = (long)SampleFloat (m_Current, SLOT_SAMPLEPOS);
	}
}

void PoshSamplerPlugin::ExecuteCommands() {
     if (m_AudioCH->IsCommandWaiting()) {
        switch (m_AudioCH->GetCommand()) {
          case LOAD:
             LoadSample (m_GUIArgs.Num, m_GUIArgs.Name, false);
             break;
          case SAVE:
             SaveSample (m_GUIArgs.Num, m_GUIArgs.Name);
             break;
          case SETVOL:
             SampleFloat (m_GUIArgs.Num, SLOT_VOLUME)=m_GUIArgs.Value;
             break;
          case SETPITCH:
             SampleFloat (m_GUIArgs.Num, SLOT_PITCHMOD)=m_GUIArgs.Value;
             break;
          case SETLOOP:
             SampleBool (m_GUIArgs.Num, SLOT_LOOP)=m_GUIArgs.Boole;
             break;
          case SETPING:
             SampleBool (m_GUIArgs.Num, SLOT_PINGPONG)=m_GUIArgs.Boole;
             break;
          case SETNOTE:
             SampleSigned (m_GUIArgs.Num, SLOT_NOTE)=m_GUIArgs.Int;
             break;
          case SETOCT:
             SampleSigned (m_GUIArgs.Num, SLOT_OCTAVE)=m_GUIArgs.Int-6;
             break;
          case SETPLAYPOINTS:
             SampleSigned (m_GUIArgs.Num, SLOT_PLAYSTART)=m_GUIArgs.Start;
             SampleSigned (m_GUIArgs.Num, SLOT_LOOPSTART)=m_GUIArgs.LoopStart;
             SampleSigned (m_GUIArgs.Num, SLOT_LOOPEND)=m_GUIArgs.End;
             break;
          case SETREC:
             if (!m_GUIArgs.Boole)
                m_RecordSlot = -1;
             else if (m_RecordSlot < 0)
             {
                m_RecordSlot = m_Current;
                m_FirstBlock = true;
             }
             break;
          case CUT:
             Cut (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case COPY:
             Copy (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case PASTE:
             Paste (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case MIX:
             Mix (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case CROP:
             Crop (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case REV:
             Reverse (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case AMP:
             Amp (m_GUIArgs.Num, m_GUIArgs.Start, m_GUIArgs.End);
             break;
          case DRAW:
             Draw (m_GUIArgs.Num, m_GUIArgs.Name);
             break;
          case SETCURRENT:
             if (m_GUIArgs.Num >= 0 && m_GUIArgs.Num < NUM_SAMPLES)
                m_Current = m_GUIArgs.Num;
             AsUnsigned (m_CurrentSample) = m_Current;
             break;
          case GETSAMPLE:
             // it's finished with whatever it was copying before
             for (int n=0; n<NUM_SAMPLES; n++) m_Loads[n].Free ();
             m_AudioCH->SetupBulkTransfer ((void*)m_SampleVec[m_Current]->GetBuffer());
             m_SampleSize = m_SampleVec[m_Current]->GetLength();
             break;
          case SETRETRIG:
             SampleBool (m_GUIArgs.Num, SLOT_RETRIG) = m_GUIArgs.Boole;
             break;
          case GETLOOP:
             m_GUIArgs.BoolEcho = SampleBool (m_Current, SLOT_LOOP);
             break;
          case GETPING:
             m_GUIArgs.BoolEcho = SampleBool (m_Current, SLOT_PINGPONG);
             break;
          case GETRETRIG:
             m_GUIArgs.BoolEcho = SampleBool (m_Current, SLOT_RETRIG);
             break;
          case GETVOL:
             m_GUIArgs.ValEcho = SampleFloat (m_Current, SLOT_VOLUME);
             break;
          case GETPITCH:
             m_GUIArgs.ValEcho = SampleFloat (m_Current, SLOT_PITCHMOD);
             break;
          case GETOCT:
             m_GUIArgs.IntEcho = SampleSigned (m_Current, SLOT_OCTAVE) + 6;
             break;
          case GETNOTE:
             m_GUIArgs.IntEcho = SampleSigned (m_Current, SLOT_NOTE);
             break;
        };
     }

     for (int n=0; n<NUM_SAMPLES; n++) TakeSample (n);

     m_Current = AsUnsigned (m_CurrentSample);
     AsBoolean (m_RecordingProp) = m_RecordSlot >= 0;
}

VectorProperty *PoshSamplerPlugin::NewSampleSettings (int Note)
{
	VectorProperty *s = new VectorProperty (Property::WriteOnly);

	s->Add (new FloatProperty  (DefaultLinearFlags, 1.0f, 0.0f, 2.0f, 0.001f, 0.1f));
	s->Add (new FloatProperty  (DefaultLinearFlags, 1.0f, 0.0f, 10.0f, 0.001f, 0.1f));
	s->Add (new ToggleProperty (Property::WriteOnly, false));
	s->Add (new ToggleProperty (Property::WriteOnly, false));
	s->Add (new SignedProperty (DefaultLinearFlags, Note, 0, 131, 1, 1));
	s->Add (new SignedProperty (DefaultLinearFlags, 0, -6, 6, 1, 1));

	s->Add (new FloatProperty  (Property::ReadOnly, -1, -1, INT_MAX, 1, 1));
	s->Add (new SignedProperty (Property::ReadOnly, 0, 0, INT_MAX, 1, 1));
	s->Add (new SignedProperty (Property::ReadOnly, 0, 0, INT_MAX, 1, 1));
	s->Add (new SignedProperty (Property::ReadOnly, INT_MAX, 0, INT_MAX, 1, 1));
	s->Add (new ToggleProperty (Property::WriteOnly, true));

	return s;
}

void PoshSamplerPlugin::InitializeSampleDescription (SampleDesc* NewDesc, int num, int Note) {
       if (NewDesc) {
          NewDesc->Position = -1;
          NewDesc->Velocity = 1.0f;
          NewDesc->Pitch = 1.0f;
          NewDesc->TriggerUp = true;
          NewDesc->Backwards = false;
          NewDesc->SampleRate = 44100;
          NewDesc->Stereo = false;
       }
}

void PoshSamplerPlugin::Describe(Spiral::Core::Description &d) {
     d.Value(DeviceVersion).Separator(" ");
     for (int n=0; n<NUM_SAMPLES; n++) {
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
     int version;
     r.Value(version);
     for (int n=0; n<NUM_SAMPLES; n++) {
         r.Value(SlotFloat (n, SLOT_VOLUME))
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
               long loopEnd = SampleSigned (n, SLOT_LOOPEND);
               LoadSample (n, Buf);
               if (loopEnd > 0 && loopEnd < m_SampleVec[n]->GetLength())
                  SampleSigned (n, SLOT_LOOPEND) = loopEnd;
            }
         }

         if (version > 3)
			 r.Value(SlotBool(n, SLOT_RETRIG));
         else
			 SampleBool(n, SLOT_RETRIG) = true;
     }
}

void PoshSamplerPlugin::LoadSample (int n, const string &Name, bool Wait) {
     m_Loads[n].Ask (Name.c_str());
     if (Wait) {
        m_Loads[n].Wait ();
        TakeSample (n);
     }
}

void PoshSamplerPlugin::TakeSample (int n) {
     if (m_Loads[n].Arrived () && m_Loads[n].IsOpen ()) {
        m_Loads[n].Swap (*m_SampleVec[n]);
        m_Loaded++;
        // andy preston - if this is not commented out, when we load a patch this overwrites the
        //                loaded data with the defaults
        // InitializeSampleDescription (m_SampleDescVec[n], n, n);
        m_SampleDescVec[n]->Backwards = false;
        m_SampleDescVec[n]->SampleRate = m_Loads[n].GetSamplerate();
        m_SampleDescVec[n]->Stereo = m_Loads[n].IsStereo();
        m_InitialPitch[n] = 1.0f;
        m_SampleDescVec[n]->Pitch = m_InitialPitch[n] * m_SampleDescVec[n]->SampleRate / (float)m_HostInfo->SAMPLERATE;
        SampleSigned (n, SLOT_LOOPEND) = m_SampleVec[n]->GetLength()-1;
     }
}

void PoshSamplerPlugin::SaveSample(int n, const string &Name)
{
	if (m_SampleVec[n]->GetLength()==0) return;

	WavFile Wav;
	Wav.SetSamplerate(m_SampleDescVec[n]->SampleRate);
	Wav.Open(Name,WavFile::WRITE,WavFile::MONO);
	Wav.Save(*m_SampleVec[n]);
}

// The editor can still be showing a selection from before the last edit.
bool PoshSamplerPlugin::ClampRange(int n, long &s, long &e) const
{
	const long length = m_SampleVec[n]->GetLength();
	s = std::max(0L, std::min(s, length));
	e = std::max(0L, std::min(e, length));
	if (s > e)
		std::swap(s, e);
	return s < e;
}

// A loop that ran to the end of the sample still does.
void PoshSamplerPlugin::LengthChanged(int n, long previous)
{
	const long last = std::max(0, m_SampleVec[n]->GetLength() - 1);
	if (GetLoopEnd(n) >= previous - 1 || GetLoopEnd(n) > last)
		SampleSigned(n, SLOT_LOOPEND) = last;
	SampleSigned(n, SLOT_LOOPSTART) = std::min(GetLoopStart(n), last);
	SampleSigned(n, SLOT_PLAYSTART) = std::min(GetPlayStart(n), last);
}

void PoshSamplerPlugin::Cut(int n, long s, long e)
{
	const long length = m_SampleVec[n]->GetLength();
	if (!ClampRange(n, s, e)) return;
	m_SampleVec[n]->GetRegion(m_CopyBuffer, s, e);
	m_SampleVec[n]->Remove(s, e);
	LengthChanged(n, length);
}

void PoshSamplerPlugin::Copy(int n, long s, long e)
{
	if (!ClampRange(n, s, e)) return;
	m_SampleVec[n]->GetRegion(m_CopyBuffer, s, e);
}

void PoshSamplerPlugin::Paste(int n, long s, long e)
{
	const long length = m_SampleVec[n]->GetLength();
	if (length==0) return;
	ClampRange(n, s, e);
	m_SampleVec[n]->Insert(m_CopyBuffer, s);
	LengthChanged(n, length);
}

void PoshSamplerPlugin::Mix(int n, long s, long e)
{
	ClampRange(n, s, e);
	if (s >= m_SampleVec[n]->GetLength()) return;
	m_SampleVec[n]->Mix(m_CopyBuffer, s);
}

void PoshSamplerPlugin::Crop(int n, long s, long e)
{
	const long length = m_SampleVec[n]->GetLength();
	if (!ClampRange(n, s, e)) return;
	m_SampleVec[n]->Remove(e, length);
	m_SampleVec[n]->Remove(0, s);
	LengthChanged(n, length);
}

void PoshSamplerPlugin::Reverse(int n, long s, long e)
{
	if (!ClampRange(n, s, e)) return;
	m_SampleVec[n]->Reverse(s, e);
}

void PoshSamplerPlugin::Draw(int n, const char *stroke)
{
	if (n < 0 || n >= NUM_SAMPLES)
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

	if (!in.eof())
		return;

	for (size_t i = 0; i < points.size(); i++)
		m_SampleVec[n]->Set(points[i].first, points[i].second);
}

void PoshSamplerPlugin::Amp(int n, long s, long e)
{
	if (m_SampleVec[n]->GetLength()==0) return;
	for (int m=0; m<m_SampleVec[n]->GetLength(); m++)
	{
		m_SampleVec[n]->Set(m,(*m_SampleVec[n])[m]*SampleFloat (n, SLOT_VOLUME));
	}
}

bool PoshSamplerPlugin::SaveExternalFiles (const string &Dir) {
     for (int n=0; n<NUM_SAMPLES; n++) {
         // if it's not empty
         if (m_SampleVec[n]->GetLength() != 0) {
            ostringstream temp;
            temp << Dir << "PoshSampler" << GetID() << "_" << n << ".wav";
            SaveSample (n, temp.str());
         }
     }
     return true;
}

void PoshSamplerPlugin::LoadExternalFiles(const string &Dir, int withID) {
     int UseID = (withID==-1) ? GetID() : withID;
     for (int n=0; n<NUM_SAMPLES;  n++) {
         ostringstream temp;
         temp << Dir << "PoshSampler" << UseID << "_" << n << ".wav";
         const long loopEnd = SampleSigned (n, SLOT_LOOPEND);
         if (loopEnd == INT_MAX && !Spumoni::Path::IsFile(temp.str()))
            continue;
         LoadSample (n, temp.str());
         if (loopEnd > 0 && loopEnd < m_SampleVec[n]->GetLength())
            SampleSigned (n, SLOT_LOOPEND) = loopEnd;
     }
}
