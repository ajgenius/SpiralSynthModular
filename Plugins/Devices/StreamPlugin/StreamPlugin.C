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
#include "StreamPlugin.h"
#include "Finite.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"
#include <algorithm>
#include <stdio.h>

using namespace std;
using namespace Spiral::Core;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new StreamPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

static const float TRIG_THRESH = 0.1;
static const float BUFSECONDS = 1.0f;

StreamPlugin::StreamPlugin() :
m_SampleL (256),
m_SampleR (256),
m_SampleRate (44100),
m_SampleSize (256),
m_ChunkHere (false),
m_SamplePos (-1),
m_Mode(STOPM)
{
	m_PluginInfo.Name = "Stream";
	m_PluginInfo.Width = 245;
	m_PluginInfo.Height = 160;
	m_PluginInfo.NumInputs = 3;
	m_PluginInfo.NumOutputs = 5;
	m_PluginInfo.PortTips.push_back ("Pitch CV");
	m_PluginInfo.PortTips.push_back ("Play Trigger");
	m_PluginInfo.PortTips.push_back ("Stop Trigger");
	m_PluginInfo.PortTips.push_back ("Left Out");
	m_PluginInfo.PortTips.push_back ("Right Out");
	m_PluginInfo.PortTips.push_back ("Finish Trigger");
	m_PluginInfo.PortTips.push_back ("Playing Trigger");
	m_PluginInfo.PortTips.push_back ("Position CV");
	AsFloat(m_Volume) = 1.0f;
	AsFloat(m_PitchMod) = 1.0f;
        m_GUIArgs.Time = 0;
        strcpy (m_GUIArgs.FileName, "");
	SetUnsigned(DeviceVersion, 1);

	m_Volume = FloatProperty(DefaultLinearFlags, 1.0, 0, 2, 0.001, 0.01);
	m_PitchMod = FloatProperty(DefaultLinearFlags, 1.0, -10, 10, 0.001, 0.01);

	RegisterSharedProperty(m_Volume, "Volume", "Volume");
	RegisterSharedProperty(m_PitchMod, "Pitch", "Pitch Modulation");
	m_TimeOut = FloatProperty(Property::ReadOnly, 0, 0, 86400, 0.01, 1);
	m_MaxTime = FloatProperty(Property::ReadOnly, 0, 0, 86400, 0.01, 1);
	m_Playing = ToggleProperty(Property::ReadOnly, false);
	RegisterSharedProperty(m_TimeOut, "TimeOut", "Current playback time");
	RegisterSharedProperty(m_MaxTime, "MaxTime", "Loaded stream length");
	RegisterSharedProperty(m_Playing, "Playing", "Playback state");
     m_FileName = StringProperty(Property::WriteOnly, "");
     RegisterSharedPropertyWithKey(m_FileName, "FILENAME", "File Name", "Loaded WAV file");
     m_Pos = FloatProperty(Property::Internal, 0, 0, 0x7FFFFF, 1, 1);
     m_StreamPos = SignedProperty(Property::Internal, 0, 0, 0x7FFFFFFF, 1, 1);
     m_GlobalPos = FloatProperty(Property::Internal, 0, 0, 0x7FFFFF, 1, 1);
     m_Pitch = FloatProperty(Property::Internal, 1.0f, 0, 16, 0.001, 0.01);
     RegisterSharedProperty(m_Pos, "Pos", "Position in the chunk");
     RegisterSharedProperty(m_StreamPos, "StreamPos", "Chunk position in the file");
     RegisterSharedProperty(m_GlobalPos, "GlobalPos", "Position in the file");
     RegisterSharedProperty(m_Pitch, "Pitch Scale", "Sample rate ratio");
	m_AudioCH->RegisterData ("File", ChannelHandler::INPUT,
                                             &m_GUIArgs.FileName, sizeof (m_GUIArgs.FileName));
	m_AudioCH->RegisterData ("FileName", ChannelHandler::OUTPUT,
                                             &m_GUIArgs.FileName, sizeof (m_GUIArgs.FileName));
	m_AudioCH->Register ("Time", &m_GUIArgs.Time);
	std::vector<std::string> none, file, time;
	file.push_back ("File");
	time.push_back ("Time");
	m_AudioCH->RegisterCommand ("SET_TIME", SET_TIME, time);
	m_AudioCH->RegisterCommand ("LOAD", LOAD, file);
	m_AudioCH->RegisterCommand ("RESTART", RESTART, none);
	m_AudioCH->RegisterCommand ("STOP", STOP, none);
	m_AudioCH->RegisterCommand ("PLAY", PLAY, none);
}

StreamPlugin::~StreamPlugin()
{
}

PluginInfo &StreamPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo& Info = SpiralPlugin::Initialise(Host);
	return Info;
}

void StreamPlugin::Reset()
{
	ResetPorts();

	if (m_File.IsOpen() && m_SampleSize > 0 && AsSigned(m_StreamPos) != 0)
		ReadChunk (0);
	m_Mode = STOPM;
	AsBoolean(m_Playing) = false;
	AsFloat(m_TimeOut) = 0;
	AsSigned(m_StreamPos) = 0;
	AsFloat(m_GlobalPos) = 0;
	m_SamplePos = -1;
	AsFloat(m_Pos) = 0;
}

void StreamPlugin::Execute() {
     if (m_File.IsOpen() && m_SampleSize > 0)
	 {
        if (!m_ChunkHere) ReadChunk (AsSigned(m_StreamPos));

        for (int n=0; n<m_HostInfo->BUFSIZE; n++) {
            bool FinTrig = false;
            float CVPitch = GetInput(0, n)*10.0f;

            if (!Spiral::Core::IsFinite(CVPitch))
				CVPitch = 0;
            if (!Spiral::Core::IsFinite(AsFloat(m_Pos)))
				AsFloat(m_Pos) = 0;
            if (!Spiral::Core::IsFinite(AsFloat(m_GlobalPos)))
				AsFloat(m_GlobalPos) = 0;
            if (GetInput (1, n) > 0) m_Mode = PLAYM;
            if (GetInput (2, n) > 0) {
               m_Mode = STOPM;
               SetTime (0);
            }

            if (AsFloat(m_Pos) < 0)
			{
               AsFloat(m_Pos) = m_SampleSize - 1;
               AsSigned(m_StreamPos) -= m_SampleSize;
               FinTrig = AsSigned(m_StreamPos) < 0;
               if (FinTrig) {
                  AsSigned(m_StreamPos) = m_File.GetSize() - m_SampleSize;
                  AsFloat(m_GlobalPos) = AsSigned(m_StreamPos);
               }

               ReadChunk (AsSigned(m_StreamPos));
            }
            else if (AsFloat(m_Pos) >= m_SampleSize)
			{
               AsFloat(m_Pos) = 0;
               AsSigned(m_StreamPos) += m_SampleSize;
               FinTrig = AsSigned(m_StreamPos) >= m_File.GetSize();
               if (FinTrig) {
                  AsSigned(m_StreamPos) = 0;
                  AsFloat(m_GlobalPos) = 0;
               }

               ReadChunk (AsSigned(m_StreamPos));
            }
            // finished trigger
            if (FinTrig) SetOutput (2, n, 1);
            else SetOutput (2, n, 0);
            if (m_Mode==PLAYM && !m_ChunkHere) {
              // still on its way from the disk: stay here till it comes
              SetOutput (0, n, 0);
              SetOutput (1, n, 0);
              SetOutput (3, n, 1);
              SetOutput (4, n, AsFloat(m_GlobalPos) / (float)m_File.GetSize());
            }
            else if (m_Mode==PLAYM) {
              // left and right outputs
              const float sampleIndex = std::min (AsFloat(m_Pos), float (m_SampleSize - 1));
              SetOutput (0, n, m_SampleL[sampleIndex] * AsFloat(m_Volume));
              SetOutput (1, n, m_SampleR[sampleIndex] * AsFloat(m_Volume));
              // play trigger
              SetOutput (3, n, 1);
              AsFloat(m_Pos) += AsFloat(m_PitchMod) + CVPitch;
              AsFloat(m_GlobalPos) += AsFloat(m_PitchMod) + CVPitch;
              float  plop = AsFloat(m_GlobalPos) / (float)m_File.GetSize();
              SetOutput (4, n, plop);
            }
            else {
              SetOutput (0, n, 0);
              SetOutput (1, n, 0);
              SetOutput (3, n, 0);
              SetOutput (4, n, 0);
            }
        }

		AsFloat(m_TimeOut) = AsFloat(m_GlobalPos) / (float)m_SampleRate;
		AsBoolean(m_Playing) = m_Mode==PLAYM;
     }
     else
     {
        // nothing to play, or not yet: a trigger still counts for when there is
        for (int port=0; port<5; port++) GetOutputBuf (port)->Zero ();
        for (int n=0; n<m_HostInfo->BUFSIZE; n++) {
            if (GetInput (1, n) > 0) m_Mode = PLAYM;
            if (GetInput (2, n) > 0) m_Mode = STOPM;
        }
     }
}

void StreamPlugin::ExecuteCommands() {
     if (m_AudioCH->IsCommandWaiting()) {
        switch (m_AudioCH->GetCommand()) {
	  case SET_TIME:
            SetTime (m_GUIArgs.Time);
            break;
          case LOAD:
            m_FileName.Value = m_GUIArgs.FileName;
            OpenStream();
            break;
	  case RESTART:
            SetTime (0);
            break;
	  case STOP:
            m_Mode = STOPM;
            break;
          case PLAY:
            m_Mode = PLAYM;
            break;
	}
     }

     if (m_File.Arrived()) StreamArrived();
}

void StreamPlugin::ReadChunk (int start)
{
	AsSigned(m_StreamPos) = start;
	m_SampleSize = std::min (256, int (m_File.GetSize() - start));
	m_ChunkHere = m_File.Read (start, m_SampleSize, m_SampleL, m_SampleR);
}

void StreamPlugin::SetTime(float seconds)
{
	if (!m_File.IsOpen() || m_SampleSize <= 0 || !Spiral::Core::IsFinite (seconds))
		return;

	seconds = std::max (0.0f, std::min (seconds, AsFloat(m_MaxTime)));
	AsFloat(m_GlobalPos) = m_SampleRate * seconds;

	const int last = m_File.GetSize() - 1;
	const int start = AsFloat(m_GlobalPos) >= last ? last : int (AsFloat(m_GlobalPos));

	if (start != AsSigned(m_StreamPos))
		ReadChunk (start);
	AsFloat(m_Pos) = 0;
	AsFloat(m_TimeOut) = seconds;
}

void StreamPlugin::OpenStream (void) {
	m_Mode = STOPM;
	AsBoolean(m_Playing) = false;
	AsFloat(m_TimeOut) = 0;
	AsFloat(m_MaxTime) = 0;
	AsSigned(m_StreamPos) = 0;
	AsFloat(m_GlobalPos) = 0;
     AsFloat(m_Pos) = 0;

	m_SampleSize = 0;
	m_File.Ask (m_FileName.Value.c_str());
}

void StreamPlugin::StreamArrived (void) {
	if (!m_File.IsOpen())
		return;

	m_SampleRate = m_File.GetSamplerate();

	if (m_File.GetSize() < 256)
		m_SampleSize = m_File.GetSize();
	else
		m_SampleSize = 256;

     ReadChunk (0);
     AsFloat(m_Pitch) = m_SampleRate / (float)m_HostInfo->SAMPLERATE;
	if (m_File.IsStereo())
	{
		AsFloat(m_Pitch) *= 2;
		AsFloat(m_MaxTime) = GetLength();
	}
	else
		AsFloat(m_MaxTime) = GetLength() / 2;
}

float StreamPlugin::GetLength (void) {
      if (m_File.IsStereo()) return m_File.GetSize() / (float)m_File.GetSamplerate ();
                        else return m_File.GetSize() / (float)m_File.GetSamplerate () * 2;
}

void StreamPlugin::Describe(Spiral::Core::Description &d) {
     d.Value(DeviceVersion).Separator(" ")
        .Value(m_Volume).Separator(" ")
        .Value(m_PitchMod).Separator(" ")
        .Value(m_FileName.Value.size()).Separator(" ")
        .Value(m_FileName).Separator(" ")
        // is it really necessary to save this lot??
        .Value(m_Pos).Separator(" ")
        .Value(m_StreamPos).Separator(" ")
        .Value(m_GlobalPos).Separator(" ")
        .Value(m_Pitch).Separator(" ").Line();
}

void StreamPlugin::Apply(Spiral::Core::Description::Reader &r) {
	int version;
	r.Value(version);

	r.Value(m_Volume).Value(m_PitchMod);
	int size;

	if (!r.Named())
		r.Value(size);
	r.Value(m_FileName);
	strncpy (m_GUIArgs.FileName, m_FileName.Value.c_str(), 255);
	m_GUIArgs.FileName[255] = 0;

	if (m_FileName.Value != "None")
	{
		OpenStream();
		m_File.Wait();
		if (m_File.Arrived()) StreamArrived();
	}
	// is it really necessary to load this lot??
	r.Value(m_Pos);
     r.Value(m_StreamPos);
     r.Value(m_GlobalPos);
	r.Value(m_Pitch);

	if (m_File.IsOpen() && m_SampleSize > 0)
     {
        const int start = AsSigned(m_StreamPos);

        if (start < 0 || start >= m_File.GetSize())
		{
           ReadChunk (0);
           SetTime (0);
        }
        else
		{
			if (start > 0)
           ReadChunk (start);
			AsFloat(m_TimeOut) = AsFloat(m_GlobalPos) / m_SampleRate;
		}

		m_File.Wait();
		if (!m_ChunkHere) ReadChunk (AsSigned(m_StreamPos));
	}
}
