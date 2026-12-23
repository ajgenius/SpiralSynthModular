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
#include "SpiralLoopPlugin.h"
#include "SpiralIcon.xpm"
#include "NoteTable.h"

#include "RiffWav.h"
#include <stdlib.h>
#include <math.h>
#include <algorithm>
#include <sstream>

using namespace std;
using namespace Spiral::Core;

static const float TRIG_THRESH = 0.1;
static const int   RECBUFFERSIZE = 16384;
static const float RECORD_GAIN = 1.0f;

#include <config.h>

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new SpiralLoopPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

///////////////////////////////////////////////////////

SpiralLoopPlugin::SpiralLoopPlugin() :
m_Id(0),
m_IntPos(0),
m_OldPos(0),
m_PlayBufPos(0),
m_Playing(true),
m_Recording(false),
m_DelMe(false),
m_RecordingSource(NULL),
m_SampleRateHz(0),
m_RecPos(0),
m_FirstRecord(true),
m_FixedRecord(false),
m_RecLength(0),
m_TickTime(0),
m_TickCurrent(0),
m_TickOutput(1.0f),
m_Triggered(false),
m_SampleSize(0),
m_NamedSample(false),
m_Load(true),
m_Loaded(0)
{
	m_GUIArgs = GUIArgs();
	m_PluginInfo.Name="SpiralLoop";
	m_PluginInfo.Width=300;
	m_PluginInfo.Height=320;
	m_PluginInfo.NumInputs=2;
	m_PluginInfo.NumOutputs=10;		
	m_PluginInfo.PortTips.push_back("Input");
	m_PluginInfo.PortTips.push_back("Play Trigger");	
	m_PluginInfo.PortTips.push_back("Output");
	m_PluginInfo.PortTips.push_back("Clock");
	m_PluginInfo.PortTips.push_back("LoopTrigger 0");
	m_PluginInfo.PortTips.push_back("LoopTrigger 1");
	m_PluginInfo.PortTips.push_back("LoopTrigger 2");
	m_PluginInfo.PortTips.push_back("LoopTrigger 3");
	m_PluginInfo.PortTips.push_back("LoopTrigger 4");
	m_PluginInfo.PortTips.push_back("LoopTrigger 5");
	m_PluginInfo.PortTips.push_back("LoopTrigger 6");
	m_PluginInfo.PortTips.push_back("LoopTrigger 7");
	SetUnsigned(DeviceVersion, 2);

	m_TicksPerLoop = SignedProperty(DefaultLinearFlags, 64, 1, 1024, 1, 1);
	m_Volume = FloatProperty(DefaultLinearFlags, 1.0, 0, 2, 0.0001, 0.01);
	m_Speed = FloatProperty(DefaultLinearFlags, 1.0, 0, 2, 0.0001, 0.01);

	RegisterSharedProperty(m_TicksPerLoop, "TicksPerLoop", "Ticks Per Loop");
	RegisterSharedProperty(m_Volume, "Volume", "Volume");
	RegisterSharedProperty(m_Speed, "Speed", "Speed");
	m_LoopPoint = SignedProperty(Property::ReadOnly, 0, 0, 2147483647, 1, 1);
	RegisterSharedProperty(m_LoopPoint, "LoopPoint", "Loop length in samples");
	m_Triggers = VectorProperty(Property::WriteOnly);

	for (int n=0; n<MAX_TRIGGERS; n++)
	{
		VectorProperty *trigger = new VectorProperty(Property::WriteOnly);
		trigger->Add(new SignedProperty(DefaultLinearFlags, 0, 0, 7, 1, 1));
		trigger->Add(new FloatProperty(DefaultLinearFlags, 0.0f, 0.0f, 1.0f, 0.001f, 0.1f));
		m_Triggers.Add(trigger);
		m_Fired[n] = false;
	}

	RegisterSharedPropertyWithKey(m_Triggers, "TRIGGERS", "Triggers", "Trigger points");
	for (int n=0; n<MAX_TRIGGERS; n++)
	{
		char key[24], hint[40];
		snprintf(key, sizeof key, "TriggerChannel%d", n);
		snprintf(hint, sizeof hint, "Trigger %d output", n + 1);
		RegisterSharedProperty(TriggerChannel(n), key, hint);
		snprintf(key, sizeof key, "TriggerTime%d", n);
		snprintf(hint, sizeof hint, "Trigger %d position", n + 1);
		RegisterSharedProperty(TriggerTime(n), key, hint);
	}

	m_TriggerCount = SignedProperty(Property::ReadOnly, 0, 0, MAX_TRIGGERS, 1, 1);
	RegisterSharedProperty(m_TriggerCount, "TriggerCount", "Triggers in use");
	m_AudioCH->Register("Length",&m_GUIArgs.Length);
	m_AudioCH->Register("Start",&m_GUIArgs.Start);
	m_AudioCH->Register("End",&m_GUIArgs.End);
	m_Pos = FloatProperty(Property::ReadOnly, 0, 0, 0x7FFFFF, 1, 1);
	RegisterSharedProperty(m_Pos, "Pos", "The playhead");
	m_AudioCH->RegisterData("Name",ChannelHandler::INPUT,&m_GUIArgs.Name,sizeof(m_GUIArgs.Name));
	m_AudioCH->RegisterData("SampleBuffer",ChannelHandler::OUTPUT_REQUEST,&m_SampleBuffer,TRANSBUF_SIZE);
	m_AudioCH->Register("SampleSize",&m_SampleSize,ChannelHandler::OUTPUT_REQUEST);
	m_AudioCH->Register("Loaded",&m_Loaded,ChannelHandler::OUTPUT);
	{
		std::vector<std::string> none, args;

		m_AudioCH->ReserveCommands(MAX_TRIGGERS);
		args.clear();
		args.push_back("Length");
		m_AudioCH->RegisterCommand("CHANGE_LENGTH", CHANGE_LENGTH, args, "f");
		args.clear();
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("COPY", COPY, args);
		m_AudioCH->RegisterCommand("CROP", CROP, none);
		args.clear();
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("CUT", CUT, args);
		m_AudioCH->RegisterCommand("DOUBLE", DOUBLE, none);
		m_AudioCH->RegisterCommand("ENDRECORD", ENDRECORD, none);
		m_AudioCH->RegisterCommand("GETSAMPLE", GETSAMPLE, none);
		m_AudioCH->RegisterFloatSnapshot("SAMPLEBUFFER", "GETSAMPLE", "SampleSize", "SampleBuffer", "Loaded");
		m_AudioCH->RegisterCommand("HALF", HALF, none);
		m_AudioCH->RegisterCommand("KEEPDUB", KEEPDUB, none);
		args.clear();
		args.push_back("Name");
		m_AudioCH->RegisterCommand("LOAD", LOAD, args, "s");
		args.clear();
		args.push_back("Start");
		m_AudioCH->RegisterCommand("MOVE", MOVE, args);
		args.clear();
		args.push_back("Start");
		m_AudioCH->RegisterCommand("SEEK", SEEK, args);
		args.clear();
		args.push_back("Start");
		args.push_back("End");
		args.push_back("Length");
		m_AudioCH->RegisterCommand("NEW_TRIGGER", NEW_TRIGGER, args, "iif");
		m_AudioCH->RegisterCommand("OVERDUB", OVERDUB, none);
		args.clear();
		args.push_back("Start");
		m_AudioCH->RegisterCommand("PASTE", PASTE, args);
		args.clear();
		args.push_back("Start");
		m_AudioCH->RegisterCommand("PASTEMIX", PASTEMIX, args);
		m_AudioCH->RegisterCommand("RECORD", RECORD, none);
		args.clear();
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("REVERSE_RANGE", REVERSE_RANGE, args);
		args.clear();
		args.push_back("Name");
		m_AudioCH->RegisterCommand("SAVE", SAVE, args, "s");
		m_AudioCH->RegisterCommand("START", START, none);
		m_AudioCH->RegisterCommand("STOP", STOP, none);
		m_AudioCH->RegisterCommand("UNDODUB", UNDODUB, none);
		args.clear();
		args.push_back("Start");
		args.push_back("End");
		m_AudioCH->RegisterCommand("ZERO_RANGE", ZERO_RANGE, args);
	}

	m_Version=2;
}

SpiralLoopPlugin::~SpiralLoopPlugin()
{
}

PluginInfo &SpiralLoopPlugin::Initialise(const HostInfo *Host)
{	
	return SpiralPlugin::Initialise(Host);
}

static int TickTime(int length, int ticks)
{
	return ticks ? length / ticks : length;
}

void SpiralLoopPlugin::Reset()
{
	ResetPorts();
	m_TickOutput=-m_TickOutput;
	m_TickTime=TickTime(m_StoreBuffer.GetLength(), AsSigned(m_TicksPerLoop));
	m_TickCurrent=0;
}

void SpiralLoopPlugin::Execute()
{
	if (InputExists(0)) SetRecordingSource(GetInput(0)->GetBuffer());
	else SetRecordingSource(NULL);

	for (int channel = 0; channel < 8; ++channel)
		GetOutputBuf(channel + 2)->Zero();

	// get the triggers active this frame
	for (unsigned int i=0; i<TriggerCount(); i++)
	{
		if (AsFloat(m_Pos) > AsFloat(TriggerTime(i))*m_StoreBuffer.GetLength() &&
			!m_Fired[i])
		{
			GetOutputBuf(AsSigned(TriggerChannel(i))+2)->Set(1);
			m_Fired[i]=true;
		}
	}

	if (GetOutput(*GetOutputBuf(0)))
	{
		// if it's looped - reset the triggers
		for (int i = 0; i < MAX_TRIGGERS; i++)
			m_Fired[i] = false;
		
		m_TickCurrent=m_TickTime;
	}	

	if (GetInput(1,0)>TRIG_THRESH) 
	{
		if (!m_Triggered)
		{
			Trigger();		
			m_Triggered=true;
		}
	}
	else m_Triggered=false;
	
	m_TickCurrent+=m_HostInfo->BUFSIZE;
	if (m_TickCurrent>=m_TickTime)
	{
		m_TickOutput=-m_TickOutput;
		m_TickTime=TickTime(m_StoreBuffer.GetLength(), AsSigned(m_TicksPerLoop));
		m_TickCurrent=0;
	}
	
	GetOutputBuf(1)->Set(m_TickOutput);
}

static bool KeepToLoop(long length, long &start, long &end)
{
	if (start > end)
		std::swap(start, end);

	start = std::max(0L, std::min(start, length));
	end = std::max(start, std::min(end, length));
	return end > start;
}

void SpiralLoopPlugin::ExecuteCommands()
{
	if (m_AudioCH->IsCommandWaiting())
	{
		switch(m_AudioCH->GetCommand())
		{
		case START			: SetPlaying(true); break;
		case STOP			: SetPlaying(false); break;
		case RECORD			: Clear(); Record(true); break;
		case OVERDUB		: Record(true); break;
		case ENDRECORD		: Record(false); break;		
		case LOAD			: m_Load.Ask(m_GUIArgs.Name); break;
		case SAVE			: SaveWav(m_GUIArgs.Name); break;
		case CUT:
			if (KeepToLoop(m_StoreBuffer.GetLength(), m_GUIArgs.Start, m_GUIArgs.End))
				Cut(m_GUIArgs.Start, m_GUIArgs.End);
			break;
		case COPY:
			if (KeepToLoop(m_StoreBuffer.GetLength(), m_GUIArgs.Start, m_GUIArgs.End))
				Copy(m_GUIArgs.Start, m_GUIArgs.End);
			break;
		case PASTE			: Paste(m_GUIArgs.Start); break;
		case PASTEMIX		: PasteMix(m_GUIArgs.Start); break;
		case ZERO_RANGE:
			if (KeepToLoop(m_StoreBuffer.GetLength(), m_GUIArgs.Start, m_GUIArgs.End))
				ZeroRange(m_GUIArgs.Start, m_GUIArgs.End);
			break;
		case REVERSE_RANGE:
			if (KeepToLoop(m_StoreBuffer.GetLength(), m_GUIArgs.Start, m_GUIArgs.End))
				ReverseRange(m_GUIArgs.Start, m_GUIArgs.End);
			break;
		case SELECT_ALL		: SelectAll(); break;
		case DOUBLE			: Double(); break;
		case HALF:
			if (m_StoreBuffer.GetLength() > 0 && m_DubBuffer.GetLength() > 0)
				Halve();
			break;
		case MOVE			: Move(m_GUIArgs.Start); break;
		case SEEK:
			if (m_GUIArgs.Start >= 0 && m_GUIArgs.Start < AsSigned(m_LoopPoint))
				SetPos(m_GUIArgs.Start); break;
		case CROP			: Crop(); break;
		case KEEPDUB:
			if (m_StoreBuffer.GetLength() > 0 && m_DubBuffer.GetLength() <= m_StoreBuffer.GetLength())
				MixDub();
			break;
		case UNDODUB		: ClearDub(); break;
		case CHANGE_LENGTH:
		{
			const int length = m_StoreBuffer.GetLength();
			const float share = std::max(0.0f, std::min(1.0f, m_GUIArgs.Length));

			AsSigned(m_LoopPoint) = share >= 1 || !length ? length : std::max(1, (int)(length * share));
			if (AsFloat(m_Pos) >= AsSigned(m_LoopPoint))
				AsFloat(m_Pos) = 0;
			break;
		}
		case NEW_TRIGGER	:
			{
				if ((int)TriggerCount() != m_GUIArgs.Start)
					cerr << "no of triggers error!" << endl;
				AddTrigger(m_GUIArgs.End, m_GUIArgs.Length);
				break;
			}
		case GETSAMPLE    	: 
			{
				// it's finished with whatever it was copying before
				m_Load.Free();
				m_AudioCH->SetupBulkTransfer((void*)m_StoreBuffer.GetBuffer());
				m_SampleSize=m_StoreBuffer.GetLength();
			} break;
		}
	}

	TakeWav(false);
}

void SpiralLoopPlugin::Describe(Spiral::Core::Description &d)
{
	d.Value(DeviceVersion).Separator(" ");
	d.Value(m_LoopPoint).Separator(" ").Value(m_Speed).Separator(" ").Value(m_Volume).Separator(" ").Value(m_TicksPerLoop).Separator(" ");
	d.Value(m_TriggerCount).Separator(" ");
	for (unsigned int i=0; i<TriggerCount(); i++)
	{
		d.Value(TriggerChannel(i)).Separator(" ").Value(TriggerTime(i)).Separator(" ");
	}
}

void SpiralLoopPlugin::Migrate(Spiral::Core::Description &d)
{
	static const size_t HEAD = 18, GROUP = 4, TRIGGER = 10;
	const vector<string> v = d.Values();
	int version = d.Version();

	if ((version != 1 && version != 2) || v.size() < HEAD + GROUP + 1)
		return;

	if (version == 2 && v.size() >= 6 && v.size() == 6 + 2 * (size_t)atoi(v[5].c_str()))
		return;

	size_t count = 0, at = 0;
	bool found = false;
	for (size_t n = 0; n * TRIGGER + HEAD + GROUP + 1 <= v.size(); n++)
	{
		size_t i = v.size() - 1 - n * TRIGGER;
		if (atoi(v[i].c_str()) == (int)n && i >= HEAD + GROUP)
		{
			count = n;
			at = i;
			found = true;
			break;
		}
	}

	size_t sample = at - GROUP - HEAD;
	if (!found || (version == 2 && sample != 0) || (version == 1 && sample != 1 && sample != 2))
		return;

	if (version == 1 && sample == 2 && atoi(v[HEAD].c_str()) > 0)
		LoadWav(v[HEAD + 1].c_str());

	Description now;
	now.SavedAs(d.SavedAs());
	now.Value(2).Value(v[7]).Value(v[8]).Value(v[9]).Value(AsSigned(m_TicksPerLoop));
	now.Value(count);
	for (size_t n = 0; n < count; n++)
	{
		const string *trigger = &v[at + 1 + n * TRIGGER];
		double angle = atof(trigger[7].c_str());
		now.Value(trigger[4]).Value(angle > 0 && angle < 360 ? (float)(angle / 360.0) : 2.0f);
	}

	d = now;
}

void SpiralLoopPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version;
	r.Value(version);
	const int file = r.Find("FILE");
	std::string path;
	m_NamedSample = file >= 0 && r.At(file, path);

	if (m_NamedSample)
	{
		if (path.empty())
			Clear();
		else
			LoadWav(path.c_str());
	}

	r.Value(m_LoopPoint).Value(m_Speed).Value(m_Volume).Value(m_TicksPerLoop);
	if (m_NamedSample && m_StoreBuffer.GetLength() > 0)
	{
		if (AsSigned(m_LoopPoint) < 1)
			AsSigned(m_LoopPoint) = 1;
		else if (AsSigned(m_LoopPoint) > m_StoreBuffer.GetLength())
			AsSigned(m_LoopPoint) = m_StoreBuffer.GetLength();
	}

	r.Value(m_TriggerCount);
	if (AsSigned(m_TriggerCount) < 0)
		AsSigned(m_TriggerCount) = 0;
	if (AsSigned(m_TriggerCount) > MAX_TRIGGERS)
		AsSigned(m_TriggerCount) = MAX_TRIGGERS;
	for (unsigned int n=0; n<TriggerCount(); n++)
	{
		m_Fired[n] = false;
		r.Value(TriggerChannel(n)).Value(TriggerTime(n));
	}
}

static const int SharedSampleID = 0x001a;

static std::string SampleFile(const std::string &Dir, int id)
{
	ostringstream name;
	name << Dir << "SpiralLoopSample" << id << ".wav";

	return name.str();
}

bool SpiralLoopPlugin::SaveExternalFiles(const string &Dir)
{
	if (!m_StoreBuffer.GetLength())
		return true;
	return WavFile::SaveSampleAsset(SampleFile(Dir, GetID()), m_Sample, m_StoreBuffer,
		m_SampleRateHz ? m_SampleRateHz : m_HostInfo->SAMPLERATE);
}

void SpiralLoopPlugin::SetVoice(SpiralPlugin *first, unsigned voice, unsigned)
{
	if (!voice)
		return;

	const SpiralLoopPlugin &source = *static_cast<SpiralLoopPlugin *>(first);
	m_StoreBuffer = source.m_StoreBuffer;
	m_SampleRateHz = source.m_SampleRateHz;
	m_DubBuffer = source.m_DubBuffer;
	m_NamedSample = true;
}

void SpiralLoopPlugin::LoadExternalFiles(const string &Dir, int withID)
{
	if (m_NamedSample)
		return;

	LoadWav(SampleFile(Dir, withID == -1 ? GetID() : withID).c_str(), true);
	if (!m_Load.IsOpen())
		LoadWav(SampleFile(Dir, SharedSampleID).c_str(), true);
}

// Not while there's audio running: it waits for the file.
bool SpiralLoopPlugin::LoadWav(const char *Filename, bool restore)
{
	m_Load.Ask(Filename);
	m_Load.Wait();
	return TakeWav(restore);
}

bool SpiralLoopPlugin::TakeWav(bool restore)
{
	if (!m_Load.Arrived() || !m_Load.IsOpen() || m_Load.GetSize() <= 0)
		return false;

	m_Load.Swap(m_StoreBuffer, m_DubBuffer);
	++m_Loaded;
	m_SampleRateHz = m_Load.GetSamplerate();
	m_Sample = m_Load.GetFilename();
	m_FirstRecord = true;
	m_FixedRecord = false;
	m_RecPos = 0;

	if (!restore || AsSigned(m_LoopPoint) <= 0 || AsSigned(m_LoopPoint) > m_StoreBuffer.GetLength())
		AsSigned(m_LoopPoint) = m_StoreBuffer.GetLength();
	AsFloat(m_Pos) = 0;

	return true;
}

void SpiralLoopPlugin::SaveWav(const char *Filename)
{
	WavFile wav;

	wav.SetSamplerate(m_SampleRateHz ? m_SampleRateHz : m_HostInfo->SAMPLERATE);
	if (m_StoreBuffer.GetLength() && wav.Open(Filename, WavFile::WRITE, WavFile::MONO) &&
		wav.Save(m_StoreBuffer) && wav.Close())
		m_Sample = Filename;
}

bool SpiralLoopPlugin::GetOutput(Sample &data)
{
	if (!m_Recording && !m_Playing)
	{
		data.Zero();
		return false;
	}
	
	if (!m_Recording && m_StoreBuffer.GetLength()==0)
	{
		data.Zero();
		return false;
	}
	
	if (m_FixedRecord && m_DubBuffer.GetLength()!=m_StoreBuffer.GetLength())
	{
		cerr<<"eek! dub and store buffers don't match!"<<endl;
	}
	
	if (m_Recording)
	{	
		RecordBuf(AsFloat(m_Pos), data.GetLength());
			
		if (!m_StoreBuffer.GetLength())
		{
			data.Zero();
			return false;
		}	
	}

	bool ret = false;

	for (int n = 0; n < data.GetLength(); ++n)
	{
		const float position = AsFloat(m_Pos);
		const float speed = AsFloat(m_Speed);
		const int index = static_cast<int>(position);
		const bool heldAtStart = index == 0 && speed == 0.0f;

		if (position >= 0.0f && index < AsSigned(m_LoopPoint) && !heldAtStart)
		{
			const float sample = m_StoreBuffer[position] + m_DubBuffer[position];
			data.Set(n, sample * AsFloat(m_Volume));
		}
		else
		{
			data.Set(n, 0);
		}

		AsFloat(m_Pos) += speed;

		if (static_cast<int>(AsFloat(m_Pos))>=AsSigned(m_LoopPoint))
		{
			ret=true;
			AsFloat(m_Pos)=0;
		}
	}
	
	m_IntPos=static_cast<int>(AsFloat(m_Pos));
	
	return ret;
}

void SpiralLoopPlugin::AllocateMem(int Length)
{		
	// We might need to keep these values (if loading workspace)
	if (AsSigned(m_LoopPoint) > Length)
		AsSigned(m_LoopPoint) = Length;
	if (AsFloat(m_Pos) > Length)
		AsFloat(m_Pos) = 0;
	
	if (AsSigned(m_LoopPoint) == 0)
		AsSigned(m_LoopPoint) = Length;
	
	if (!m_StoreBuffer.Allocate(Length) ||
	    !m_DubBuffer.Allocate(Length))
	{
		cerr<<"AllocateMem can't allocate any more memory!"<<endl;
		Clear();
	}
}

void SpiralLoopPlugin::Clear()
{
	m_StoreBuffer.Clear();
	m_DubBuffer.Clear();
	m_Load.Ask(""); // nor whatever is still loading
	m_Sample.clear();
	m_SampleRateHz = 0;
	m_RecPos = 0;
	AsFloat(m_Pos) = 0;
	m_FixedRecord=false;
	m_FirstRecord=true;
	AsSigned(m_LoopPoint)=0;
}

void SpiralLoopPlugin::RecordBuf(float Pos, int Length)
{
	if (!m_RecordingSource) return;

	if (m_FirstRecord)
	{
		// Find out if we want a fixed length record
		// based on the last sample length, or not
		if (m_StoreBuffer.GetLength())
		{
			m_FixedRecord=true;
		}
		else
		{
			m_FixedRecord=false;
			m_RecBuffer.Allocate(RECBUFFERSIZE);
			m_SampleRateHz = m_HostInfo->SAMPLERATE;
			m_RecPos=0;
		}

		m_FirstRecord=false;
		m_RecLength=0;
		m_OldPos=Pos;
	}
	
	if (m_FixedRecord)
	{
		m_RecLength=AsSigned(m_LoopPoint);
				
		if (Pos>=m_StoreBuffer.GetLength())
		{
			Pos=0;
		}
			
		for (int n=0; n<Length; n++)
		{			
			// just add directly to the old buffer
			float temp=m_DubBuffer[static_cast<int>(Pos)]+m_RecordingSource[n]*RECORD_GAIN;
			
			// fill in all the samples between the speed jump with the same value
			m_DubBuffer.Set((int)Pos,temp);
			
			for (int i=static_cast<int>(m_OldPos); i<=static_cast<int>(Pos); i++)
			{
				m_DubBuffer.Set(i,temp);
			}
						
			m_OldPos=Pos;
			Pos+=AsFloat(m_Speed);
			
			if (Pos>=m_StoreBuffer.GetLength())
			{
				Pos-=m_StoreBuffer.GetLength();				
				
				// remember to fill up to the end of the last buffer
				for (int i=static_cast<int>(m_OldPos); i<m_StoreBuffer.GetLength(); i++)
				{
					m_DubBuffer.Set(i,temp);
				}
				
				// and the beggining of this one
				for (int i=0; i<Pos; i++)
				{
					m_DubBuffer.Set(i,temp);
				}
				
				m_OldPos=0;
			}
			
		}
	}
	else
	{
		for (int n=0; n<Length; n++)
		{							
			// see if we need a new buffer
			if (m_RecPos>=RECBUFFERSIZE)
			{
				// put the two buffers together
				m_StoreBuffer.Add(m_RecBuffer);				
				m_RecPos=0;
			}
				
			m_RecBuffer.Set(m_RecPos,m_RecordingSource[n]*RECORD_GAIN);
			
			m_RecLength++;
			m_RecPos++;
		}
	}
}

void SpiralLoopPlugin::EndRecordBuf()
{
	m_FirstRecord = true;	

	if (!m_FixedRecord)
	{
		if (m_RecPos>0)
	{
			if (m_RecPos<m_RecBuffer.GetLength())
			m_RecBuffer.CropTo(m_RecPos);
		m_StoreBuffer.Add(m_RecBuffer);
		m_RecPos=0;
	}

		m_DubBuffer.Allocate(m_StoreBuffer.GetLength());
	}

	AsSigned(m_LoopPoint) = m_StoreBuffer.GetLength();
}

void SpiralLoopPlugin::Crop()
{
	if (AsSigned(m_LoopPoint)<m_StoreBuffer.GetLength())
	{
		m_StoreBuffer.CropTo(AsSigned(m_LoopPoint));
		m_DubBuffer.CropTo(AsSigned(m_LoopPoint));
	}
}

void SpiralLoopPlugin::Double()
{
	Crop();
	
	m_StoreBuffer.Add(m_StoreBuffer);
	m_DubBuffer.Add(m_DubBuffer);
	AsSigned(m_LoopPoint)=m_StoreBuffer.GetLength();
}

void SpiralLoopPlugin::MatchLength(int Len)
{
	// set the length, and make sure enough data is allocated
	if (m_StoreBuffer.GetLength()>Len)
	{
		SetLength(Len);
		return;
	}
	else
	{
		// if it's empty
		if (!m_StoreBuffer.GetLength())
		{			
			AllocateMem(Len);
			m_StoreBuffer.Zero();
		}
		else 
		// there is something in the buffer already, but we need to
		// add on some extra data to make the length the same
		{
			int ExtraLen=Len-m_StoreBuffer.GetLength();
			m_StoreBuffer.Expand(ExtraLen);
			m_DubBuffer.Expand(ExtraLen);		
		}
	}
}

void SpiralLoopPlugin::Cut(int Start, int End)
{
	Copy(Start, End);
	m_StoreBuffer.Remove(Start, End);
	const int length = m_StoreBuffer.GetLength();

	if (!length)
		m_Sample.clear();
	if (length < AsSigned(m_LoopPoint))
		AsSigned(m_LoopPoint) = length;
	if (AsFloat(m_Pos) >= AsSigned(m_LoopPoint))
		AsFloat(m_Pos) = 0;

	m_DubBuffer.Allocate(length);
}

void SpiralLoopPlugin::Copy(int Start, int End)
{
	m_StoreBuffer.GetRegion(m_CopyBuffer, Start, End);
}

void SpiralLoopPlugin::Paste(int Start)
{
	const int length = m_StoreBuffer.GetLength();

	m_StoreBuffer.Insert(m_CopyBuffer, std::max(0, std::min(Start, length)));
	if (m_StoreBuffer.GetLength() == length)
		return;

	if (AsSigned(m_LoopPoint) == length)
		AsSigned(m_LoopPoint) = m_StoreBuffer.GetLength();

	m_DubBuffer.Allocate(m_StoreBuffer.GetLength());
}

void SpiralLoopPlugin::PasteMix(int Start)
{
	const int length = m_StoreBuffer.GetLength();

	if (length && m_CopyBuffer.GetLength())
		m_StoreBuffer.Mix(m_CopyBuffer, Start >= 0 && Start < length ? Start : 0);
}

void SpiralLoopPlugin::ZeroRange(int Start, int End)
{
	for (int n=Start; n<End; n++)
	{
		m_StoreBuffer.Set(n,0);
	}
}

void SpiralLoopPlugin::ReverseRange(int Start, int End)
{
	m_StoreBuffer.Reverse(Start,End);
}

void SpiralLoopPlugin::Halve()
{
	m_StoreBuffer.Shrink(m_StoreBuffer.GetLength()/2);
	m_DubBuffer.Shrink(m_DubBuffer.GetLength()/2);

	if (m_StoreBuffer.GetLength()<AsSigned(m_LoopPoint))
	{
		AsSigned(m_LoopPoint)=m_StoreBuffer.GetLength();
	}

	if (AsFloat(m_Pos) >= AsSigned(m_LoopPoint))
	{
		AsFloat(m_Pos)=0;
	}
}

void SpiralLoopPlugin::SelectAll()
{
}

void SpiralLoopPlugin::Move(int Start)
{
	const int length = m_StoreBuffer.GetLength();

	if (!length)
		return;

	Start %= length;
	m_StoreBuffer.Move(Start < 0 ? Start + length : Start);
}
