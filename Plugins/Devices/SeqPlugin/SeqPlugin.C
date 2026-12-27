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
#include "SeqPlugin.h"
#include "Compatibility.h"
#include "config.h"
#include <algorithm>
#include <cmath>
#include "SpiralIcon.xpm"
#include "NoteTable.h"

using namespace std;
using namespace Spiral::Core;

// for note on's
static const float TRIGGER_LEV=0.1;

extern "C" {
SpiralPlugin* SpiralPlugin_CreateInstance()
{
	return new SeqPlugin;
}

const char** SpiralPlugin_GetIcon()
{
	return SpiralIcon_xpm;
}

const char *SpiralPlugin_GetHostVersion() { return PACKAGE_VERSION; }
const char *SpiralPlugin_GetHostABI() { return SSM_HOST_ABI; }
int SpiralPlugin_GetType() { return SPIRAL_PLUGIN_TYPE_DEVICE; }

int SpiralPlugin_GetID()
{
	return 0x0011;
}

string SpiralPlugin_GetName()
{
	return "Sequencer";
}

string SpiralPlugin_GetGroupName()
{
	return "Sequencing";
}
}

///////////////////////////////////////////////////////

SeqPlugin::SeqPlugin() :
m_Revision(1),
m_Update(true),
m_InPattern(0),
m_Value(0),
m_CurrentNoteCV(0),
m_CurrentTriggerCV(0),
m_SoundingNote(-1),
m_InNoteDown(false),
m_InNoteID(0),
m_Triggered(false)
{
	SetUnsigned(DeviceVersion, 2);

	// Internal: the device moves these itself, and the editor sends commands
	m_Time = FloatProperty(Property::ReadOnly | Property::Internal, 0.0f, 0.0f, 3600.0f, 0.001f, 0.1f);
	m_Length = FloatProperty(DefaultLinearFlags | Property::Internal, 10.0f, 0.0f, 3600.0f, 0.001f, 0.1f);
	m_SpeedMod = FloatProperty(DefaultLinearFlags | Property::Internal, 1.0f, -2.0f, 2.0f, 0.001f, 0.1f);
	m_Loop = ToggleProperty(Property::WriteOnly | Property::Internal, true);
	m_NoteCut = ToggleProperty(Property::WriteOnly | Property::Internal, false);
	m_CurrentPattern = SignedProperty(DefaultLinearFlags | Property::Internal, 0, 0, NUM_PATTERNS - 1, 1, 1);
	m_Patterns = VectorProperty(Property::WriteOnly | Property::Internal);

	RegisterSharedProperty(m_Time, "Position", "Position in the pattern");
	RegisterSharedProperty(m_Length, "Length", "Pattern length");
	RegisterSharedProperty(m_SpeedMod, "Speed", "How fast the pattern plays; below zero it plays backwards");
	RegisterSharedProperty(m_Loop, "Loop", "Loop the pattern");
	RegisterSharedProperty(m_NoteCut, "Note Cut", "Note CV drops to 0 when a note ends");
	RegisterSharedProperty(m_CurrentPattern, "Pattern", "Current pattern");
	RegisterSharedProperty(m_Patterns, "Patterns", "Patterns");
	PatternsFromMaps();
	m_AudioCH->Register("Value",&m_Value);
	Publish();

	m_PluginInfo.Name="Sequencer";
	m_PluginInfo.Width=540;
	m_PluginInfo.Height=290;
	m_PluginInfo.NumInputs=4;
	m_PluginInfo.NumOutputs=2;
	m_PluginInfo.PortTips.push_back("Play Trigger");
	m_PluginInfo.PortTips.push_back("Speed CV");
	m_PluginInfo.PortTips.push_back("Input Pitch CV");
	m_PluginInfo.PortTips.push_back("Input Trigger CV");
	m_PluginInfo.PortTips.push_back("Output Pitch");
	m_PluginInfo.PortTips.push_back("Output Trigger");
}

PluginInfo &SeqPlugin::Initialise(const HostInfo *Host)
{
	return SpiralPlugin::Initialise(Host);
}

void SeqPlugin::SetPattern(int n)
{
	if (n >= 0 && n < NUM_PATTERNS && n != AsSigned(m_CurrentPattern))
	{
		vector<Note> &notes = m_Eventmap[AsSigned(m_CurrentPattern)].notes;
		for (size_t i = 0; i < notes.size(); ++i)
			notes[i].on = false;
		m_SoundingNote=-1;
		m_CurrentTriggerCV=0;
		if (AsBoolean(m_NoteCut)) m_CurrentNoteCV=0;
		AsSigned(m_CurrentPattern)=n;
		++m_Revision;
	}
}

void SeqPlugin::Publish()
{
	SSMCompat::TryLock lock(m_Exchange);
	if (!lock.Acquired())
		return;

	m_View.time=AsFloat(m_Time);
	if (m_View.revision == m_Revision)
		return;

	m_View.pattern=AsSigned(m_CurrentPattern);
	m_View.map=m_Eventmap[AsSigned(m_CurrentPattern)];
	m_View.length=AsFloat(m_Length);
	m_View.speed=AsFloat(m_SpeedMod);
	m_View.update=m_Update;
	m_View.cut=AsBoolean(m_NoteCut);
	m_View.revision=m_Revision;
}

void SeqPlugin::ApplyEdits()
{
	SSMCompat::TryLock lock(m_Exchange);
	if (!lock.Acquired())
		return;

	for (size_t i = 0; i < m_Edits.size(); ++i)
	{
		const EditNote &edit = m_Edits[i];
		if (edit.pattern < 0 || edit.pattern >= NUM_PATTERNS)
			continue;

		vector<Note> &notes = m_Eventmap[edit.pattern].notes;
		if (edit.erase)
		{
			if (edit.index < 0 || edit.index >= int(notes.size()))
				continue;

			notes.erase(notes.begin()+edit.index);
			if (edit.pattern == AsSigned(m_CurrentPattern))
			{
				if (m_SoundingNote == edit.index)
				{
					m_SoundingNote=-1;
					m_CurrentTriggerCV=0;
					if (AsBoolean(m_NoteCut)) m_CurrentNoteCV=0;
				} else if (m_SoundingNote>edit.index) --m_SoundingNote;
			}

			if (m_InNoteDown && m_InPattern == edit.pattern)
			{
				if (m_InNoteID == edit.index)
					m_InNoteDown = false;
				else if (m_InNoteID > edit.index)
					--m_InNoteID;
			}
		}
		else if (edit.note.key < 0 || edit.note.key >= 132)
			continue;
		else if (edit.index == int(notes.size()))
			notes.push_back(edit.note);
		else if (edit.index >= 0 && edit.index < int(notes.size()))
		{
			Note &n=notes[edit.index];
			bool sounding=n.on;
			n=edit.note;
			n.on=sounding;
			if (edit.pattern==AsSigned(m_CurrentPattern) && m_SoundingNote==edit.index)
				m_CurrentNoteCV=NoteTable[n.key];
		}

		++m_Revision;
	}

	m_Edits.clear();
}

void SeqPlugin::ExecuteCommands()
{
	ApplyEdits();
	if (m_AudioCH->IsCommandWaiting() && SSMCompat::IsFinite(m_Value))
	{
		Pattern &map=m_Eventmap[AsSigned(m_CurrentPattern)];
		switch (m_AudioCH->GetCommand()) {
		case PATTERN:
			if (m_Value >= 0 && m_Value < NUM_PATTERNS)
				SetPattern(int(m_Value));
			break;
		case LENGTH:
			map.end = AsFloat(m_Length) = std::max(0.f, std::min(30.f, m_Value));
			break;
		case SPEED:
			AsFloat(m_SpeedMod) = std::max(-2.f, std::min(2.f, m_Value));
			break;
		case ZOOM:
			map.zoom=std::max(.01f,std::min(2.f,m_Value));
			map.pixels=int(100/map.zoom);
			break;
		case UPDATE:
			m_Update = m_Value != 0;
			break;
		case NOTE_CUT:
			AsBoolean(m_NoteCut) = m_Value != 0;
			break;
		case CLEAR:
			map.notes.clear();
			m_SoundingNote=-1;
			m_CurrentTriggerCV=0;
			if (AsBoolean(m_NoteCut)) m_CurrentNoteCV=0;
			if (m_InPattern == AsSigned(m_CurrentPattern))
				m_InNoteDown = false;
			break;
		}

		++m_Revision;
	}

	Publish();
}

void SeqPlugin::Execute()
{
	float Speed;

	for (int n=0; n<m_HostInfo->BUFSIZE; n++)
	{
		if (GetInputPitch(0,n)>0)
		{
			if (!m_Triggered)
			{
				float Freq=GetInputPitch(0,n);

				// Notes 0 to 16 trigger patterns 0 to 16
				// No other notes catered for
				for (int i=0; i<NUM_PATTERNS; i++)
				{
					if (feq(Freq,NoteTable[i],0.01f))
					{
						SetPattern(i);
						break;
					}
				}

				AsFloat(m_Time)=0;
				m_Triggered=true;
			}
		}
		else
		{
			m_Triggered=false;
		}


		if (InputExists(1))
			Speed =(1.1025f/m_HostInfo->SAMPLERATE) * (GetInput(1,n)+1.0f);
		else
			Speed =1.1025f/m_HostInfo->SAMPLERATE;

		if (!m_InNoteDown)
		{
			// Check trigger
			if (GetInput(3,n)>TRIGGER_LEV)
			{
				m_InNoteDown=true;

				float Freq=GetInputPitch(2,n);

				int NoteNum=0;
				for (int i=0; i<131; i++)
				{
					if (feq(Freq,NoteTable[i],0.01f))
					{
						NoteNum=i;
						break;
					}
				}

				m_InPattern=AsSigned(m_CurrentPattern);
				Pattern &map=m_Eventmap[m_InPattern];
				m_InNoteID=int(map.notes.size());
				const float start = int(AsFloat(m_Time) * map.pixels) / float(map.pixels);
				map.notes.push_back(Note(start, NoteNum, 0.5f, 1));
				++m_Revision;
				m_InNoteTime=AsFloat(m_Time);
			}
		}
		else
		{
			// Check trigger
			if (GetInput(3,n)<TRIGGER_LEV)
			{
				m_Eventmap[m_InPattern].notes[m_InNoteID].length=AsFloat(m_Time)-m_InNoteTime;
				++m_Revision;
				m_InNoteDown=false;
			}
		}



		vector<Note> &notes = m_Eventmap[AsSigned(m_CurrentPattern)].notes;
		for (int i = 0; i < int(notes.size()); ++i)
		{
			Note &note=notes[i];
			bool on=AsFloat(m_Time)>note.start && AsFloat(m_Time)<note.start+note.length;
			if (on == note.on)
				continue;

			note.on=on;
			if (on)
			{
				m_SoundingNote=i;
				m_CurrentNoteCV=NoteTable[note.key];
				m_CurrentTriggerCV=1;
			} else if (m_SoundingNote==i) {
				m_SoundingNote=-1;
				m_CurrentTriggerCV=0;
				if (AsBoolean(m_NoteCut)) m_CurrentNoteCV=0;
			}
		}

		SetOutputPitch(0,n,m_CurrentNoteCV);
		SetOutput(1,n,m_CurrentTriggerCV);
		AsFloat(m_Time)+=Speed*AsFloat(m_SpeedMod);

		if (AsFloat(m_Time)>AsFloat(m_Length))
		{
			AsFloat(m_Time)=0;
		}

		if (AsFloat(m_Time)<0)
		{
			AsFloat(m_Time)=AsFloat(m_Length);
		}
	}
}

void SeqPlugin::PatternsFromMaps()
{
	while (m_Patterns.size())
		m_Patterns.RemoveLast();

	for (int i = 0; i < NUM_PATTERNS; ++i)
	{
		const Pattern &p = m_Eventmap[i];
		VectorProperty *pattern = new VectorProperty(Property::WriteOnly);
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.type, 0, 0x7FFFFF, 1, 1));
		pattern->Add(new FloatProperty(DefaultLinearFlags, p.zoom, 0.01f, 2.0f, 0.001f, 0.1f));
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.gridX, 0, 0x7FFFFF, 1, 1));
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.gridY, 1, 1000, 1, 1));
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.pixels, 1, 10000, 1, 1));
		pattern->Add(new FloatProperty(DefaultLinearFlags, p.begin, -3600.0f, 3600.0f, 0.001f, 0.1f));
		pattern->Add(new FloatProperty(DefaultLinearFlags, p.end, -3600.0f, 3600.0f, 0.001f, 0.1f));
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.pos, 0, 0x7FFFFF, 1, 1));
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.last, 0, 0x7FFFFF, 1, 1));
		pattern->Add(new FloatProperty(DefaultLinearFlags, p.bar, -3600.0f, 3600.0f, 0.001f, 0.1f));
		pattern->Add(new SignedProperty(DefaultLinearFlags, p.beats, 0, 0x7FFFFF, 1, 1));

		VectorProperty *notes = new VectorProperty(Property::WriteOnly);
		for (size_t k = 0; k < p.notes.size(); ++k)
		{
			const Note &n = p.notes[k];
			VectorProperty *note = new VectorProperty(Property::WriteOnly);
			note->Add(new FloatProperty(DefaultLinearFlags, n.start, -3600.0f, 3600.0f, 0.001f, 0.1f));
			note->Add(new SignedProperty(DefaultLinearFlags, n.key, 0, 131, 1, 1));
			note->Add(new FloatProperty(DefaultLinearFlags, n.length, -3600.0f, 3600.0f, 0.001f, 0.1f));
			note->Add(new SignedProperty(DefaultLinearFlags, n.type, 0, 0x7FFFFF, 1, 1));
			notes->Add(note);
		}

		pattern->Add(notes);
		m_Patterns.Add(pattern);
	}
}

static VectorProperty &Row(VectorProperty &rows, int n)
{
	return *(VectorProperty *)rows[n];
}

static float FloatAt(VectorProperty &row, int n)
{
	return AsFloat((*(FloatProperty *)row[n]));
}

static int SignedAt(VectorProperty &row, int n)
{
	return AsSigned((*(SignedProperty *)row[n]));
}

void SeqPlugin::Describe(Spiral::Core::Description &d)
{
	ApplyEdits();
	PatternsFromMaps();
	d.Value(2).Separator(" ").Value(AsFloat(m_Time)).Separator(" ").Value(AsFloat(m_Length))
	 .Separator(" ").Value(AsFloat(m_SpeedMod)).Separator(" ").Value(AsBoolean(m_Loop))
	 .Separator(" ").Value(AsBoolean(m_NoteCut)).Separator(" ").Value(AsSigned(m_CurrentPattern));
	for (int i = 0; i < NUM_PATTERNS; ++i)
	{
		VectorProperty &p = Row(m_Patterns, i);
		VectorProperty &notes = Row(p, NOTES);
		d.Separator(" ").Value("EventMap").Separator(" ").Value(SignedAt(p, TYPE))
		 .Separator(" ").Value(FloatAt(p, ZOOM_LEVEL)).Separator(" ").Value(SignedAt(p, GRID_X))
		 .Separator(" ").Value(SignedAt(p, GRID_Y)).Separator(" ").Value(SignedAt(p, PIXELS))
		 .Separator(" ").Value(FloatAt(p, BEGIN)).Separator(" ").Value(FloatAt(p, END))
		 .Separator(" ").Value(SignedAt(p, POSITION)).Separator(" ").Value(SignedAt(p, LAST))
		 .Separator(" ").Value(FloatAt(p, BAR)).Separator(" ").Value(SignedAt(p, BEATS))
		 .Separator(" ").Value(notes.size());
		for (unsigned k = 0; k < notes.size(); ++k)
		{
			VectorProperty &note = Row(notes, k);
			d.Separator(" ").Value(FloatAt(note, 0)).Separator(" ").Value(SignedAt(note, 1))
			 .Separator(" ").Value(FloatAt(note, 2)).Separator(" ").Value(SignedAt(note, 3));
		}
	}
}

void SeqPlugin::Apply(Spiral::Core::Description::Reader &r)
{
	int version=0;
	r.Value(version);
	if (version==2)
		r.Value(AsFloat(m_Time)).Value(AsFloat(m_Length)).Value(AsFloat(m_SpeedMod))
		 .Value(AsBoolean(m_Loop)).Value(AsBoolean(m_NoteCut)).Value(AsSigned(m_CurrentPattern));
	if (r.Failed() || (version!=1 && version!=2) || AsSigned(m_CurrentPattern)<0 ||
	    AsSigned(m_CurrentPattern)>=NUM_PATTERNS || !SSMCompat::IsFinite(AsFloat(m_Time)) ||
	    !SSMCompat::IsFinite(AsFloat(m_Length)) || !SSMCompat::IsFinite(AsFloat(m_SpeedMod)) ||
	    AsFloat(m_Length)<0 || AsFloat(m_Length)>3600 || fabs(AsFloat(m_Time))>3600)
		return r.Fail();

	for (int n = 0; n < NUM_PATTERNS; ++n)
	{
		Pattern &p = m_Eventmap[n];
		string marker;
		int count=0;
		r.Value(marker).Value(p.type).Value(p.zoom).Value(p.gridX).Value(p.gridY)
		 .Value(p.pixels).Value(p.begin).Value(p.end).Value(p.pos).Value(p.last)
		 .Value(p.bar).Value(p.beats).Value(count);
		if (r.Failed() || marker!="EventMap" || count<0 || size_t(count)>r.Remaining()/4 ||
		    p.gridY<1 || p.gridY>1000 || p.pixels<1 || p.pixels>10000 ||
		    !SSMCompat::IsFinite(p.zoom) || p.gridX<0)
			return r.Fail();

		p.notes.clear();
		for (int i = 0; i < count; ++i)
		{
			Note note(0,0,0,0);
			r.Value(note.start).Value(note.key).Value(note.length).Value(note.type);
			if (r.Failed() || note.key<0 || note.key>=132 ||
			    !SSMCompat::IsFinite(note.start) || !SSMCompat::IsFinite(note.length) ||
			    fabs(note.start)>3600 || fabs(note.length)>3600)
				return r.Fail();

			p.notes.push_back(note);
		}
	}
	PatternsFromMaps();
	m_InNoteDown=false;
	m_Triggered=false;
	m_SoundingNote=-1;
	m_CurrentNoteCV=m_CurrentTriggerCV=0;
	++m_Revision;
	Publish();
}
