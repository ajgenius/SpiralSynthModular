// SPDX-License-Identifier: GPL-2.0-or-later
#include <limits>
#include "SequencerPlugin.h"
#include <sstream>
#include <memory>
#include <iomanip>
#include <locale>
#include "EventBuffer.h"
#include "NoteTable.h"
#include "SpiralIcon.xpm"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <config.h>

using namespace Spiral::Core;

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

static SpiralPlugin *CreateInstance()
{
	return new SequencerPlugin;
}

static const DeviceDescriptor Descriptor = { ModuleManifest, SpiralIcon_xpm, CreateInstance };

extern "C" const DeviceDescriptor *SpiralPlugin_GetDevice()
{
	return &Descriptor;
}

SequencerPlugin::SequencerPlugin():
	m_Pattern(Property::ReadOnly, 0, 0, 15, 1, 1),
	m_PlayPattern(Property::ReadOnly, 0, 0, 15, 1, 1),
	m_Patterns(Property::WriteOnly | Property::Internal),
	m_PatternLength(Property::ReadOnly, 0, 0, 86400, .001f, 1),
	m_Copied(Property::ReadOnly, false),
	m_Follow(Property::WriteOnly, true),
	m_AutoRecord(Property::WriteOnly, true),
	m_SequenceMode(Property::WriteOnly, false),
	m_TriggerMode(DefaultLinearFlags, 0, 0, 3, 1, 1),
	m_ViewSequence(Property::ReadOnly, 1, 1, 16, 1, 1),
	m_PlaySequence(Property::ReadOnly, 1, 1, 16, 1, 1),
	m_SequenceCount(Property::ReadOnly, 1, 1, 16, 1, 1),
	m_ViewRevision(Property::ReadOnly, 0, 0, 65535, 1, 1),
	m_Selected(0), m_Active(0), m_SelectHigh(false), m_ImportedLength(0),
	m_ResumeSequence(Property::WriteOnly | Property::Internal, 0, 0, 15, 1, 1),
	m_ResumeFrame(Property::WriteOnly | Property::Internal, 0, 0, std::numeric_limits<uint32_t>::max(), 1, 1),
	m_RecordActivity(Property::ReadOnly, 0, 0, 4, 1, 1),
	m_PlayingState(Property::ReadOnly, false),
	m_RecordingState(Property::ReadOnly, false),
	m_NoteCut(Property::WriteOnly, false),
	m_ClipChanged(false),
	m_NotesChanged(false),
	m_Chase(false),
	m_Length(DefaultLinearFlags, 10 / 1.1025f, 0, 3600, 0.01f, 1),
	m_Speed(DefaultLinearFlags, 1, -2, 2, 0.01f, 0.1f),
	m_Position(Property::ReadOnly, 0, 0, 86400, 0.01f, 1),
	m_ShownEnd(Property::ReadOnly, 0, 0, 86400, 0.001f, 1),
	m_ShownGrid(Property::ReadOnly, .125f, 0, 60, 0.0001f, .05f),
	m_ShownGridNote(Property::ReadOnly, Sixteenth, NoGrid, LastNote, 1, 1),
	m_RecordSnap(Property::WriteOnly, false),
	m_Zoom(Property::ReadOnly, 1, .01f, 2, .01f, .1f),
	m_Pixels(Property::ReadOnly, 100, 1, 10000, 1, 1),
	m_LastTempo(0),
	m_GridTiming(),
	m_ShownAutoEnd(Property::ReadOnly, true),
	m_NoteCount(Property::ReadOnly, 0, 0, EventClip::MaxEvents, 1, 1),
	m_LiveConnected(false),
	m_OutputQueue(new Outgoing[QUEUED_EVENTS]),
	m_Queued(0),
	m_QueueHead(0),
	m_BlockFrame(0),
	m_Overflow(false),
	m_Playing(true),
	m_Recording(false),
	m_Armed(false),
	m_Phase(0),
	m_RecordStart(0), m_RecordFrame(0),
	m_OriginalTempo(0),
	m_TempoPaused(false),
	m_Next(0),
	m_NextID(0),
	m_IDWrapped(false),
	m_Rate(48000)
{
	std::memset(m_Pedal, 0, sizeof(m_Pedal));
	std::memset(m_Bend, 0, sizeof(m_Bend));
	std::fill(m_BendOwner, m_BendOwner + 16, Playback);
	std::memset(m_KeysDown, 0, sizeof(m_KeysDown));
	m_KeyCells.reserve(128);
	m_Tails[Live] = m_Tails[Playback] = 0;
	m_Held[Playback].reserve(MAX_HELD);
	m_Held[Live].reserve(MAX_HELD);
	m_OverdubHeld.reserve(EventBuffer::Capacity);
	std::memset(&m_Args, 0, sizeof(m_Args));
	RegisterSharedProperty(m_Patterns, "Patterns", "Patterns");
	RegisterSharedProperty(m_Order.Rows, "Sequences", "Pattern sequence");
	RegisterSharedProperty(m_Order.Enabled, "Order Enabled", "Advance through the pattern sequence");
	RegisterSharedProperty(m_ResumeSequence, "Resume Sequence", "Playing pattern index");
	RegisterSharedProperty(m_ResumeFrame, "Resume Frame", "Position at the clip sample rate");
	RegisterSharedProperty(m_TriggerMode, "Trigger Mode", "Pattern select, Start / Retrigger, Stop or Gate");
	RegisterSharedProperty(m_Pattern, "Pattern", "Pattern shown in the editor");
	RegisterSharedProperty(m_PlayPattern, "Play Pattern", "Pattern playing");
	RegisterSharedProperty(m_Order.Step, "Order Step", "Current row in the pattern order");
	RegisterSharedProperty(m_PatternLength, "Pattern Length", "Length in seconds, zero for automatic");
	RegisterSharedProperty(m_Copied, "Copied", "A pattern is available to paste");
	RegisterSharedProperty(m_Follow, "Follow Pattern", "Show the playing pattern");
	RegisterSharedProperty(m_AutoRecord, "Auto Record", "Add live notes to the selected pattern during playback");

	for (unsigned i = 0; i < PatternOrder::Capacity; ++i)
	{
		std::ostringstream label;
		label << "Step" << i;
		m_Steps[i] = SignedProperty(Property::ReadOnly, m_Order.Row(i), -1, 15, 1, 1);
		RegisterSharedProperty(m_Steps[i], label.str(), "Pattern number or -1 to repeat from the first row");
	}

	RegisterSharedProperty(m_SequenceMode, "Sequence Mode", "Choose a stored sequence by pitch");
	RegisterSharedProperty(m_ViewSequence, "Sequence", "The sequence shown and edited, from one");
	RegisterSharedProperty(m_PlaySequence, "Play Sequence", "The sequence that plays, from one");
	RegisterSharedProperty(m_SequenceCount, "Sequence Count", "Number of stored sequences");

	RegisterSharedProperty(m_ViewRevision, "Sequence View Revision",
		"Changes when the editor displays a different clip");
	RegisterSharedProperty(m_Length, "Length", "Clip length in seconds, 0 to end with the last note");
	RegisterSharedProperty(m_Speed, "Speed", "How fast the sequence plays; below zero it plays backwards");
	RegisterSharedProperty(m_NoteCut, "Note Cut", "Note CV drops to 0 while the gate is closed");
	RegisterSharedProperty(m_PlayingState, "Playing", "Playing now");
	RegisterSharedProperty(m_RecordActivity, "Record Activity",
		"Monitoring, auto-record, armed, overwriting or paused");
	RegisterSharedProperty(m_RecordingState, "Recording", "Overwrite is armed or active");
	RegisterSharedProperty(m_Position, "Position", "Seconds played");
	RegisterSharedPropertyWithKey(m_ShownEnd, "End", "Sequence End", "Where the viewed sequence stops, in seconds");
	RegisterSharedPropertyWithKey(m_ShownGridNote, "Grid", "Sequence Grid",
		"The viewed sequence's grid as a note value: 0 quarter, 1 dotted quarter, 2 eighth, 3 sixteenth, 4 half, 5 dotted half, -1 none");
	RegisterSharedPropertyWithKey(m_ShownGrid, "Grid Step", "Sequence Grid Step",
		"The viewed sequence's grid in seconds at its tempo");
	RegisterSharedProperty(m_RecordSnap, "Record Snap",
		"Move recorded notes to the nearest grid line and keep their durations");
	RegisterSharedProperty(m_ShownAutoEnd, "Auto End", "The viewed sequence ends with its last event");
	RegisterSharedProperty(m_NoteCount, "Notes", "Notes in the clip");
	RegisterSharedProperty(m_Zoom, "Zoom", "Seconds shown in a hundred pixels");
	RegisterSharedProperty(m_Pixels, "Pixels", "Pixels shown for a second");
	m_AudioCH->Register("Index", &m_Args.Index, ChannelHandler::INPUT);
	m_AudioCH->Register("Key", &m_Args.Key, ChannelHandler::INPUT);
	m_AudioCH->Register("Velocity", &m_Args.Velocity, ChannelHandler::INPUT);
	m_AudioCH->Register("Start", &m_Args.Start, ChannelHandler::INPUT);
	m_AudioCH->Register("End", &m_Args.End, ChannelHandler::INPUT);
	m_AudioCH->RegisterTable("NoteRows");
	m_AudioCH->RegisterTable("KeysDown");
	m_AudioCH->RegisterData("GridTiming", ChannelHandler::OUTPUT, m_GridTiming, sizeof(m_GridTiming), 'd');
	std::memset(m_RecordStatus, 0, sizeof(m_RecordStatus));
	m_AudioCH->RegisterData("Record Status", ChannelHandler::OUTPUT, m_RecordStatus, sizeof(m_RecordStatus), 's');
	std::vector<std::string> none, note, edit, index, position;
	note.push_back("Start");
	note.push_back("End");
	note.push_back("Key");
	note.push_back("Velocity");
	edit.push_back("Index");
	edit.insert(edit.end(), note.begin(), note.end());
	index.push_back("Index");
	position.push_back("Start");
	std::vector<std::string> step(index);
	step.push_back("Key");
	m_AudioCH->RegisterCommand("SET_STEP", SET_STEP, step);
	m_AudioCH->RegisterCommand("SELECT_PATTERN", SELECT_PATTERN, index);
	m_AudioCH->RegisterCommand("PLAY_PATTERN", PLAY_PATTERN, index);
	m_AudioCH->RegisterCommand("COPY_PATTERN", COPY_PATTERN, none);
	m_AudioCH->RegisterCommand("PASTE_PATTERN", PASTE_PATTERN, none);
	m_AudioCH->RegisterCommand("SET_LENGTH", SET_LENGTH, position);
	m_AudioCH->RegisterCommand("TOGGLE_RECORD", TOGGLE_RECORD, none);
	m_AudioCH->RegisterCommand("TOGGLE_PLAY", TOGGLE_PLAY, none);
	m_AudioCH->RegisterCommand("PLAY", PLAY, none);
	m_AudioCH->RegisterCommand("STOP", STOP, none);
	m_AudioCH->RegisterCommand("RECORD", RECORD, none);
	m_AudioCH->RegisterCommand("CLEAR", CLEAR, none);
	m_AudioCH->RegisterCommand("ADD_NOTE", ADD_NOTE, note);
	m_AudioCH->RegisterCommand("EDIT_NOTE", EDIT_NOTE, edit);
	m_AudioCH->RegisterCommand("DELETE_NOTE", DELETE_NOTE, index);
	m_AudioCH->RegisterCommand("SET_END", SET_END, position);
	m_AudioCH->RegisterCommand("SET_GRID", SET_GRID, index);
	m_AudioCH->RegisterCommand("AUTO_END", AUTO_END, index);
	m_AudioCH->RegisterCommand("SET_POSITION", SET_POSITION, position);
	m_AudioCH->RegisterCommand("ZOOM", ZOOM, position);
	m_AudioCH->RegisterCommand("SELECT_SEQUENCE", SELECT_SEQUENCE, index);
	m_AudioCH->RegisterCommand("PLAY_SEQUENCE", PLAY_SEQUENCE, index);
	m_AudioCH->RegisterCommand("ADD_SEQUENCE", ADD_SEQUENCE, none);
	m_AudioCH->RegisterCommand("DELETE_SEQUENCE", DELETE_SEQUENCE, none);
	m_Version = 0;
	SetUnsigned(DeviceVersion, 5);
	m_PluginInfo.Name = "Sequencer";
	m_PluginInfo.Width = 420;
	m_PluginInfo.Height = 260;
	m_PluginInfo.NumInputs = InputCount;
	m_PluginInfo.NumOutputs = OutputCount;
	m_PluginInfo.PortTips.push_back("Sequence");
	m_PluginInfo.PortTips.push_back("Tempo");
	m_PluginInfo.PortTips.push_back("Speed CV");
	m_PluginInfo.PortTips.push_back("Record Events");
	m_PluginInfo.PortTips.push_back("Record Pitch CV");
	m_PluginInfo.PortTips.push_back("Record Gate CV");
	m_PluginInfo.PortTips.push_back("Events");
	m_PluginInfo.PortTips.push_back("Note CV");
	m_PluginInfo.PortTips.push_back("Gate CV");
	m_PluginInfo.PortTips.push_back("End");
	m_Clip.Clear(m_Rate);
	SavedSequence first;
	first.Capture(m_Clip);
	first.Automatic = false;
	first.AppendTo(m_Patterns);
}

SequencerPlugin::~SequencerPlugin()
{
	delete[] m_OutputQueue;
}

PluginInfo &SequencerPlugin::Initialise(const HostInfo *Host)
{
	PluginInfo &info = SpiralPlugin::Initialise(Host);
	m_PluginInfo.PortTypes.assign(m_PluginInfo.NumInputs + m_PluginInfo.NumOutputs, Sample::CONTROL);
	SetInPortType(m_PluginInfo, EventsIn, Sample::EVENT);
	SetOutPortType(m_PluginInfo, EventsOut, Sample::EVENT);
	m_Rate = Host && Host->SAMPLERATE > 0 ? (unsigned)Host->SAMPLERATE : 48000;

	if (!m_Clip.Count())
		m_Clip.Clear(m_Rate);

	Published();
	PublishGrid();

	return info;
}

uint64_t SequencerPlugin::Frames(double seconds) const
{
	return seconds > 0 ? uint64_t(std::min(seconds, 86401.0) * m_Clip.Rate() + .5) : 0;
}

uint64_t SequencerPlugin::ManualEnd(unsigned index) const
{
	if (m_Sequences.empty())
	{
		const uint64_t end = Frames(AsFloat(m_Length));
		return end ? std::min<uint64_t>(end, EventClip::Limit(m_Clip.Rate())) : m_Clip.Length();
	}

	if (!index && AsFloat(m_Length) != m_ImportedLength)
		return std::min<uint64_t>(EventClip::Limit(m_Sequences[0].Rate),
			uint64_t(double(AsFloat(m_Length)) * m_Sequences[0].Rate + .5));
	const SavedSequence &pattern = m_Sequences[index];

	return !pattern.Automatic && !pattern.ManualEnd ? pattern.Length : pattern.ManualEnd;
}

bool SequencerPlugin::AutoEnd(unsigned index) const
{
	if (m_Sequences.empty() || (!index && AsFloat(m_Length) != m_ImportedLength))
		return !ManualEnd(index);
	return m_Sequences[index].Automatic;
}

double SequencerPlugin::SequenceTempo(unsigned index) const
{
	const double own = index && index < m_Sequences.size() ? m_Sequences[index].Tempo : m_OriginalTempo;
	return ClipTempo::Valid(own) ? own : ClipTempo::Valid(m_LastTempo) ? m_LastTempo : 120;
}

double SequencerPlugin::StepFrames() const
{
	static const int sixteenths[] = {4, 6, 2, 1, 8, 12};
	const int note = m_Selected < m_Sequences.size() ? m_Sequences[m_Selected].Grid : int(Sixteenth);
	if (note < 0 || note > LastNote)
		return 0;

	return 15.0 * sixteenths[note] * m_Clip.Rate() / SequenceTempo(m_Selected);
}

void SequencerPlugin::PublishGrid()
{
	const double rate = m_Clip.Rate();
	const double step = StepFrames();
	m_GridTiming[0] = rate;
	m_GridTiming[1] = step;
	m_GridTiming[2] = 15.0 * rate / SequenceTempo(m_Selected);
	SetFloat(m_ShownGrid, float(step / rate));
	SetSigned(m_ShownGridNote, m_Selected < m_Sequences.size() ? m_Sequences[m_Selected].Grid : int(Sixteenth));
}

double SequencerPlugin::GridFrames() const
{
	return ValueAsBoolean(m_RecordSnap) ? StepFrames() : 0;
}

uint64_t SequencerPlugin::ClipLength(unsigned index) const
{
	return !m_Sequences.empty() && AutoEnd(index) ? m_Sequences[index].ContentEnd : ManualEnd(index);
	}

void SequencerPlugin::Queue(unsigned frame, const Event &value)
{
	if (m_Queued == QUEUED_EVENTS)
{
		m_Overflow = true;
		return;
	}

	Outgoing &out = m_OutputQueue[(m_QueueHead + m_Queued) % QUEUED_EVENTS];
	out.Frame = m_BlockFrame + frame;
	++m_Queued;
	out.Value = value;
}

int SequencerPlugin::NextID()
{
	if (m_NextID < INT_MAX && !m_IDWrapped)
		return ++m_NextID;

	m_IDWrapped = true;
	for (;;)
	{
		m_NextID = m_NextID == INT_MAX ? 1 : m_NextID + 1;
		bool used = false;
		for (unsigned s = 0; s < 2; ++s)
			for (unsigned i = 0; i < m_Held[s].size(); ++i)
				used = used || m_Held[s][i].Off.ID == m_NextID;
		if (!used)
			return m_NextID;
	}
}

float SequencerPlugin::OutputPedal(int channel) const
{
	return std::max(m_Pedal[Playback][channel], m_Pedal[Live][channel]);
}

void SequencerPlugin::QueuePedal(unsigned frame, int channel, float value)
{
	Event event;
	event.Type = Event::Controller;
	event.Channel = channel;
	event.Parameter = 64;
	event.Value = value;
	Queue(frame, event);
}

void SequencerPlugin::QueueRelease(unsigned frame, const Event &off)
{
	const float pedal = OutputPedal(off.Channel);
	if (pedal >= .5f)
		QueuePedal(frame, off.Channel, 0);
	Queue(frame, off);
	if (pedal >= .5f)
		QueuePedal(frame, off.Channel, pedal);
}

void SequencerPlugin::ReleaseTail(Source source, unsigned frame)
{
	std::vector<Held> &notes = m_Held[source];
	for (unsigned i = 0; i < notes.size(); ++i)
	{
		if (notes[i].KeyDown)
			continue;

		QueueRelease(frame, notes[i].Off);
		notes.erase(notes.begin() + i);
		--m_Tails[source];
		return;
	}
}

void SequencerPlugin::ReleaseNotes(Source source, unsigned frame, int channel, bool keysToo)
{
	std::vector<Held> &notes = m_Held[source];
	const float pedal = OutputPedal(channel);
	bool releasing = false;
	unsigned keep = 0;

	for (unsigned i = 0; i < notes.size(); ++i)
	{
		if (notes[i].Off.Channel == channel && (keysToo || !notes[i].KeyDown))
		{
			if (!releasing && pedal >= .5f)
				QueuePedal(frame, channel, 0);
			releasing = true;
			Queue(frame, notes[i].Off);

			if (!notes[i].KeyDown)
				--m_Tails[source];
		}
		else
		{
			if (keep != i)
				notes[keep] = notes[i];
			++keep;
		}
	}

	notes.resize(keep);
	if (releasing && pedal >= .5f)
		QueuePedal(frame, channel, pedal);
}

void SequencerPlugin::Pedal(Source source, unsigned frame, const Event &event)
{
	const int channel = event.Channel;
	const float previous = OutputPedal(channel);
	m_Pedal[source][channel] = event.Value;
	Event cc = event;
	cc.Value = OutputPedal(channel);
		if (cc.Value != previous || cc.Value == event.Value)
		Queue(frame, cc);
	if (event.Value < .5f)
		ReleaseNotes(source, frame, channel, false);
}

void SequencerPlugin::Emit(Source source, unsigned frame, const Event &event)
{
	if (m_Overflow)
		return;

	std::vector<Held> &notes = m_Held[source];
	Event value = event;
		if (event.Type == Event::NoteOn)
		{
			if (notes.size() == notes.capacity())
		{
			if (!m_Tails[source])
				return;

			ReleaseTail(source, frame);
		}

		value.ID = NextID();
		Held note;
		note.InputID = event.ID;
		note.KeyDown = true;
		note.Off = value;
		note.Off.Type = Event::NoteOff;
		notes.push_back(note);
	}
	else if (event.Type == Event::NoteOff)
	{
		unsigned i = 0;
		while (i < notes.size() && !(notes[i].KeyDown && notes[i].Off.Channel == event.Channel &&
					     notes[i].InputID == event.ID))
			++i;
			if (i == notes.size())
			return;

		value.ID = notes[i].Off.ID;
		if (m_Pedal[source][event.Channel] >= .5f)
				{
			notes[i].KeyDown = false;
			notes[i].Off = value;
					if (++m_Tails[source] > MAX_PEDAL_TAILS)
				ReleaseTail(source, frame);
			return;
		}

		QueueRelease(frame, value);
		notes.erase(notes.begin() + i);
		return;
				} else if (event.Type == Event::Controller && event.Parameter == 64)
	{
		Pedal(source, frame, event);
		return;
			}
	else if (event.Type == Event::Controller && (event.Parameter == 120 || event.Parameter == 123))
	{
				if (event.Parameter == 123 && m_Pedal[source][event.Channel] >= .5f)
		{
			for (unsigned i = 0; i < notes.size(); ++i)
				if (notes[i].Off.Channel == event.Channel && notes[i].KeyDown)
				{
					notes[i].KeyDown = false;
					++m_Tails[source];
				}

			while (m_Tails[source] > MAX_PEDAL_TAILS)
				ReleaseTail(source, frame);
		}
		else
			ReleaseNotes(source, frame, event.Channel, true);
		return;
	}
		else if (event.Type == Event::Controller && event.Parameter == 121)
	{
		Queue(frame, event);
		m_Pedal[source][event.Channel] = 0;
		const float pedal = OutputPedal(event.Channel);

		if (pedal != 0)
			QueuePedal(frame, event.Channel, pedal);
		ReleaseNotes(source, frame, event.Channel, false);
		RestoreBend(source, frame, event.Channel, true);
		return;
	}
	else if (event.Type == Event::PitchBend)
	{
		m_Bend[source][event.Channel] = event.Value;
		m_BendOwner[event.Channel] = source;
	}
	else if (event.Type == Event::Reset)
	{
		if (source == Live && (!m_Playing || m_Recording))
		{
			notes.clear();
			m_Tails[source] = 0;
			std::memset(m_Pedal[source], 0, sizeof(m_Pedal[source]));
			std::memset(m_Bend[source], 0, sizeof(m_Bend[source]));
			Queue(frame, event);
			return;
		}

		ReleaseAll(source, frame);
		return;
	}

	Queue(frame, value);
}

void SequencerPlugin::RestoreBend(Source source, unsigned frame, int channel, bool reset)
		{
	const Source other = source == Live ? Playback : Live;
	const float previous = reset ? 0 : m_Bend[m_BendOwner[channel]][channel];
	m_Bend[source][channel] = 0;
	m_BendOwner[channel] = other;
			if (previous != m_Bend[other][channel])
	{
		Event bend;
		bend.Type = Event::PitchBend;
		bend.Channel = channel;
		bend.Value = m_Bend[other][channel];
		Queue(frame, bend);
}
}

void SequencerPlugin::ReleaseAll(Source source, unsigned frame)
{
	for (int channel = 0; channel < 16; ++channel)
	{
		if (m_Pedal[source][channel] != 0)
{
	const float previous = OutputPedal(channel);
			m_Pedal[source][channel] = 0;
			const float pedal = OutputPedal(channel);

			if (pedal != previous)
				QueuePedal(frame, channel, pedal);
		}

		if (!m_Held[source].empty())
			ReleaseNotes(source, frame, channel, true);
		if (m_Bend[source][channel] != 0 || m_BendOwner[channel] == source)
			RestoreBend(source, frame, channel, false);
	}
}

void SequencerPlugin::Start(bool record)
{
	if (record)
	{
		if (m_Recording)
			return;

		FinishNotes(0);
		m_InputNotes.BeginTake();
		m_Armed = false;
		m_RecordStart = m_Phase;

		if (m_Selected != m_Active)
		{
			m_RecordStart = m_Playing ? m_Phase * m_Clip.Rate() / m_Sequences[m_Active].Rate : 0;
			const uint64_t end = ClipLength(m_Selected);

			if (!AutoEnd(m_Selected) && end)
				m_RecordStart %= end;
		}

		m_RecordFrame = m_RecordStart;
		m_RecordClock.Reset();
		m_Take.Clear(m_Clip.Rate());
		m_RecordStatus[0] = 0;
		m_Recording = true;

		if (m_Selected == m_Active)
		{
			ReleaseAll(Playback, 0);
			m_Playing = true;
		}

		return;
	}

	if (!m_Playing)
	{
		m_Clock.Reset();
		m_Phase = 0;
		m_Next = 0;
	}

	m_Playing = true;
	if (m_Armed)
		Start(true);
}

void SequencerPlugin::FinishNotes(unsigned frame)
{
	Event release;
	if (m_InputNotes.Finish(release))
	{
		if (!m_Recording)
			OverdubEvent(release, frame);
		else if (!m_Take.Append(m_RecordFrame, release))
			std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Clip full. Held notes release at the end.");
	}

	while (!m_OverdubHeld.empty())
	{
		Event off = m_OverdubHeld.back().On;
		off.Type = Event::NoteOff;
		OverdubEvent(off, frame);
	}
}

void SequencerPlugin::PunchOut(unsigned frame)
{
	FinishNotes(frame);
	if (!MergeRecording())
		std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Take exceeds capacity. Original clip retained.");
	m_Recording = false;
	if (m_Selected == m_Active)
	{
		m_Next = 0;
		while (m_Next < m_Clip.Count() && m_Clip.FrameAt(m_Next) < m_Phase)
			++m_Next;
	}
}

void SequencerPlugin::Stop(unsigned frame)
{
	ReleaseAll(Playback, frame);
	if (m_Recording)
		PunchOut(frame);
	else
		FinishNotes(frame);
	m_Playing = m_Armed = false;
}

void SequencerPlugin::InputEvent(const Event &event, unsigned frame, bool record)
{
	if (record && !m_Recording)
		OverdubEvent(event, frame);
	else if (record && event.Type != Event::Reset && !m_Take.Append(m_RecordFrame, event))
	{
		std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Recording stopped at clip capacity");
		Stop(frame);
	}

	Emit(Live, frame, event);
}

namespace
{
	struct RollRow
	{
		Event Note;
		bool Down;

		RollRow(const EventClip &clip, int key, uint64_t cursor): Down(false)
		{
			for (unsigned i = 0; i < clip.Count(); ++i)
			{
		const Event &event = clip.At(i);
				if (event.TimeStamp.Frame >= cursor)
					break;

				if (event.Type == Event::NoteOn && event.NoteNum == key)
				{
					Note = event;
					Down = true;
				}
				else if (event.Type == Event::Reset || (Down && event.Type == Event::NoteOff &&
					event.ID == Note.ID && event.Channel == Note.Channel))
					Down = false;
			}
		}

		bool Unchanged(const RollRow &other) const
		{
			return Down == other.Down && (!Down || (Note.ID == other.Note.ID &&
				Note.Channel == other.Note.Channel && Note.TimeStamp.Frame == other.Note.TimeStamp.Frame &&
				Note.Frequency == other.Note.Frequency && Note.Volume == other.Note.Volume));
		}

		Event Release() const
		{
			Event off = Note;
			off.Type = Event::NoteOff;
			return off;
		}
	};
}

void SequencerPlugin::OverdubEvent(const Event &event, unsigned frame)
{
	if (event.Type != Event::NoteOn && event.Type != Event::NoteOff)
		return;

	uint64_t at = m_Phase;
	if (m_Selected != m_Active)
		at = m_Phase * m_Clip.Rate() / m_Sequences[m_Active].Rate;
	const uint64_t limit = ClipLength(m_Selected);
	if (limit && (m_Selected == m_Active || !AutoEnd(m_Selected)) &&
	    (at > limit || (at == limit && event.Type == Event::NoteOn)))
		at %= limit;

	if (event.Type == Event::NoteOn)
	{
		for (std::vector<HeldNote>::iterator i = m_OverdubHeld.begin();
		     i != m_OverdubHeld.end(); ++i) {
			if (i->Start == at && i->On.NoteNum == event.NoteNum)
			{
				m_OverdubHeld.erase(i);
			break;
			}
		}

		HeldNote held;
		held.On = event;
		held.Start = at;

		if (m_OverdubHeld.size() == m_OverdubHeld.capacity())
			std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Too many simultaneous notes");
		else
			m_OverdubHeld.push_back(held);
		return;
	}

	for (size_t i = 0; i < m_OverdubHeld.size(); ++i)
	{
		const HeldNote note = m_OverdubHeld[i];
		if (note.On.ID != event.ID || note.On.Channel != event.Channel)
			continue;

		m_OverdubHeld.erase(m_OverdubHeld.begin() + i);
		uint64_t end = at > note.Start ? at : std::max<uint64_t>(ClipLength(m_Selected), note.Start + 1);
		const uint64_t start = EventClip::QuantizedStart(note.Start, GridFrames(), AutoEnd(m_Selected) ? 0 : limit);
		end = start + (end - note.Start);
		const RollRow before(m_Clip, note.On.NoteNum, m_Selected == m_Active ? at : 0);

		if (m_Clip.Count() + 2 > EditCapacity() ||
		    !m_Clip.AddNote(start, end, note.On.Channel, note.On.NoteNum, note.On.Volume))
			std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Clip full. Note not recorded.");
		else
		{
			CaptureClip();
			if (before.Down && !before.Unchanged(RollRow(m_Clip, note.On.NoteNum, at)))
				Emit(Playback, frame, before.Release());
			m_ClipChanged = true;
		}

		return;
	}
}

bool SequencerPlugin::MergeRecording()
{
	if (m_RecordFrame == m_RecordStart && !m_Take.Count())
		return true;

	if (!m_Clip.Count())
	{
		const uint64_t loopEnd = AutoEnd(m_Selected) ? 0 : ClipLength(m_Selected);
		if (!m_Take.AppendFrom(m_Clip, m_RecordFrame))
			std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Clip full. Held notes release at the end.");
		m_Take.Extend(m_RecordFrame);
		if (m_Take.Count() > EditCapacity())
			return false;

		m_Take.SnapStarts(m_RecordStart, m_RecordFrame, GridFrames(), loopEnd);
		m_Clip.Swap(m_Take);
		Published();
		return true;
	}

	EventClip merged;
	if (!BuildTake(merged))
		return false;

	m_Clip.Swap(merged);
	Published();
	return true;
}

bool SequencerPlugin::BuildTake(EventClip &merged) const
{
	const uint64_t loopEnd = AutoEnd(m_Selected) ? 0 : ClipLength(m_Selected);
	if (!merged.CopyBefore(m_Clip, m_RecordStart))
		return false;

	int base = -1;
	for (unsigned i = 0; i < m_Clip.Count(); ++i)
		if (m_Clip.At(i).Type == Event::NoteOn || m_Clip.At(i).Type == Event::NoteOff)
			base = std::max(base, m_Clip.At(i).ID);

	for (unsigned i = 0; i < m_Take.Count(); ++i)
	{
		Event event = m_Take.At(i);
		if (event.Type == Event::NoteOn || event.Type == Event::NoteOff)
		{
			const int64_t id = int64_t(base) + 1 + event.ID;
			if (id > INT_MAX)
				return false;

			event.ID = (int)id;
		}

		if (!merged.Append(m_Take.FrameAt(i), event))
			return false;
	}

	if (!merged.AppendFrom(m_Clip, m_RecordFrame) || merged.Count() > EditCapacity())
		return false;

	merged.Extend(m_RecordFrame);
	merged.SnapStarts(m_RecordStart, m_RecordFrame, GridFrames(), loopEnd);
	return true;
}

static uint64_t ContentEnd(const EventClip &clip, const std::vector<NoteSpan> &notes)
{
	const unsigned count = clip.Count();
	uint64_t end = count ? std::max(uint64_t(1), clip.FrameAt(count - 1)) : 0;
	for (unsigned i = count; i && clip.FrameAt(i - 1) == clip.FrameAt(count - 1); --i)
		if (clip.At(i - 1).Type != Event::NoteOff)
			end = clip.FrameAt(i - 1) + 1;
	for (size_t i = 0; i < notes.size(); ++i)
		if (!notes[i].Closed())
			end = std::max(end, clip.Length());
	return end;
}

void SequencerPlugin::NoteRows(const EventClip &clip, const std::vector<NoteSpan> &notes, std::vector<double> &cells)
{
	cells.resize(notes.size() * NOTE_CELLS);
	for (size_t i = 0; i < notes.size(); ++i)
	{
		const NoteSpan &note = notes[i];
		double *row = &cells[i * NOTE_CELLS];
		row[NOTE_START] = double(note.Start) / clip.Rate();
		row[NOTE_END] = double(note.End) / clip.Rate();
		row[NOTE_KEY] = note.Note.NoteNum;
		row[NOTE_VELOCITY] = note.Note.Volume;
		row[NOTE_INDEX] = note.OnEvent;
		row[NOTE_CHANNEL] = note.Note.Channel;
	}
}

void SequencerPlugin::ShowRows(const std::vector<double> &rows)
{
	std::vector<double> cells(rows);
	m_AudioCH->PublishTable("NoteRows", cells);
	SetUnsigned(m_NoteCount, rows.size() / NOTE_CELLS);
}

void SequencerPlugin::Published()
{
	CaptureClip();
	ShowNotes();
}

void SequencerPlugin::CaptureClip()
{
	m_Clip.ArrangeRows();
	m_NotesChanged = true;
	if (m_Sequences.empty())
		return;

	std::vector<NoteSpan> notes;
	m_Clip.Notes(notes);
	SavedSequence &seq = m_Sequences[m_Selected];
	seq.Capture(m_Clip);
	seq.ContentEnd = ContentEnd(m_Clip, notes);
}

void SequencerPlugin::ShowNotes()
{
	m_NotesChanged = false;
	std::vector<NoteSpan> notes;
	m_Clip.Notes(notes);
				if (m_Sequences.empty())
	{
		std::vector<double> cells;
		NoteRows(m_Clip, notes, cells);
		m_AudioCH->PublishTable("NoteRows", cells);
		SetUnsigned(m_NoteCount, notes.size());
		return;
	}

	NoteRows(m_Clip, notes, m_Rows[m_Selected]);
	ShowRows(m_Rows[m_Selected]);
}

void SequencerPlugin::PublishSelection()
{
	PublishGrid();
	SetUnsigned(m_ViewSequence, m_Selected + 1);
	SetUnsigned(m_ViewRevision, (AsUnsigned(m_ViewRevision) + 1) & 65535);
}

void SequencerPlugin::ShowSequence(unsigned index)
{
	if (index != m_Selected && !m_Recording)
		FinishNotes(0);
	if (m_NotesChanged)
		ShowNotes();
	const SavedSequence &seq = m_Sequences[index];
	m_Selected = index;
	seq.Open(m_Clip);
	ShowRows(m_Rows[index]);
	PublishSelection();
}

unsigned SequencerPlugin::EditCapacity() const
{
	unsigned capacity = EventClip::MaxEvents;
	for (size_t i = 0; i < m_Sequences.size(); ++i)
		if (i != m_Selected)
			capacity -= m_Sequences[i].Events.size();
	return capacity;
}

void SequencerPlugin::ChoosePlayback(unsigned index)
{
	if (m_Active == index)
		return;

	const uint64_t from = m_Sequences[m_Active].Rate, to = m_Sequences[index].Rate;
	ReleaseAll(Playback,0);
	m_Active = index;
	SetUnsigned(m_PlaySequence, index + 1);

	if (!m_Playing)
	{
		m_Phase = m_Next = 0;
		m_Clock.Reset();
		return;
	}

	const PlaybackView clip = PlaybackForBlock(0);
	m_Phase = from ? m_Phase * to / from : 0;

	if (clip.End && m_Phase >= clip.End)
		m_Phase %= clip.End;
	m_Next = 0;
	while (m_Next < clip.Count && clip.Events[m_Next].TimeStamp.Frame < m_Phase)
		++m_Next;
	m_Chase = true;
}

void SequencerPlugin::EnsureBank()
{
	if (!m_Sequences.empty())
		return;

	const uint64_t end = ClipLength(0);
	m_Sequences.resize(1);
	SavedSequence &first = m_Sequences.front();
	first.Automatic = !end;
	first.ManualEnd = end;
	first.Tempo = m_OriginalTempo;
	Published();
	SetFirstLength();
	m_AudioCH->Set("Length", m_ImportedLength);
}

void SequencerPlugin::EditEndpoint(bool setTime)
{
	if (m_Recording)
		return;

	if (setTime && !(m_Args.Start > 0 && m_Args.Start <= 86400 &&
	                  Frames(m_Args.Start) && Frames(m_Args.Start) <= EventClip::Limit(m_Clip.Rate())))
		return;

	const bool automatic = !setTime && m_Args.Index != 0;
	const uint64_t end = setTime ? Frames(m_Args.Start) : ManualEnd(m_Selected);
	if (!automatic && !end)
		return;

	EnsureBank();
	SavedSequence &seq = m_Sequences[m_Selected];
	seq.Automatic = automatic;
	seq.ManualEnd = end;
	if (!m_Selected)
	{
		SetFirstLength();
		m_AudioCH->Set("Length", m_ImportedLength);
	}
}

void SequencerPlugin::EnsurePattern(unsigned index)
		{
	EnsureBank();
	if (index >= m_Sequences.size())
	{
		const size_t first = m_Sequences.size();
		m_Sequences.resize(index + 1);
		for (size_t i= first; i<= index; ++i)
				{
			m_Sequences[i].Rate = m_Rate;
			m_Rows[i].clear();
		}

		SetUnsigned(m_SequenceCount, m_Sequences.size());
	}

	ValueSetBoolean(m_SequenceMode, true);
	m_AudioCH->Set("Sequence Mode", true);
					}

void SequencerPlugin::AddSequence()
{
	if (m_Recording || m_Sequences.size() >= 16)
		return;

	FinishNotes(0);
	EnsureBank();
	m_Sequences.resize(m_Sequences.size() + 1);
	m_Selected = m_Sequences.size() - 1;
	SavedSequence &added = m_Sequences.back();
	added.Automatic =true;
	added.ManualEnd = 0;
	added.Tempo = 0;
	m_Clip.Clear(m_Rate);
	Published();
	ValueSetBoolean(m_SequenceMode, true);
	m_AudioCH->Set("Sequence Mode", true);
	PublishSelection();
	SetUnsigned(m_SequenceCount, m_Sequences.size());
}

void SequencerPlugin::SetFirstLength()
{
	const SavedSequence &first = m_Sequences.front();
	m_ImportedLength = first.Automatic ? 0 : float(double(first.ManualEnd) / first.Rate);
	SetFloat(m_Length, m_ImportedLength);
}

void SequencerPlugin::SetFirstSettings()
		{
	SetFirstLength();
	const SavedSequence &first = m_Sequences.front();
	m_OriginalTempo = first.Tempo;
}

void SequencerPlugin::DeleteSequence()
			{
	if (m_Recording || m_Sequences.size() <= 1)
		return;

	if (m_Active == m_Selected)
	{
		Stop(0);
		m_Phase = m_Next =0;
		m_Clock.Reset();
	}
	else if (m_Selected < m_Active)
		--m_Active;
	m_OverdubHeld.clear();
	for (size_t i= m_Selected + 1; i< m_Sequences.size(); ++i)
		m_Rows[i-1].swap(m_Rows[i]);
	m_Sequences.erase(m_Sequences.begin() + m_Selected);
	if (!m_Selected)
					{
		SetFirstSettings();
		m_AudioCH->Set("Length", m_ImportedLength);
					}

	const unsigned last = m_Sequences.size() - 1;
	m_Active = std::min(m_Active, last);
	ShowSequence(std::min(m_Selected, last));
	SetUnsigned(m_PlaySequence, m_Active + 1);
	SetUnsigned(m_SequenceCount, m_Sequences.size());
}

void SequencerPlugin::SetVoice(SpiralPlugin *, unsigned, unsigned voices)
{
	m_Voices.Configure(voices);
	m_ExtraVoices.resize(m_Voices.Count() - 1);
	SizeVoiceBuffers();
}

void SequencerPlugin::SizeVoiceBuffers()
{
	for (size_t i = 0; i < m_ExtraVoices.size();
				++i)
		if (m_ExtraVoices[i].Pitch.GetLength() != m_HostInfo->BUFSIZE)
		{
			m_ExtraVoices[i].Pitch.Allocate(m_HostInfo->BUFSIZE);
			m_ExtraVoices[i].Gate.Allocate(m_HostInfo->BUFSIZE);
		}
}

void SequencerPlugin::ChangeAudioFormat()
{
	SpiralPlugin::Reset();
	m_Rate = m_HostInfo->SAMPLERATE;
	SizeVoiceBuffers();
			}

Sample *SequencerPlugin::VoiceOutput(unsigned port, unsigned voice)
{
	if (port == EventsOut || port >= OutputCount || voice >= m_Voices.Count())
		return NULL;

	if (!voice || port == EndOut)
		return GetOutputBuf(port);
	return port == NoteCV ? &m_ExtraVoices[voice - 1].Pitch : &m_ExtraVoices[voice - 1].Gate;
}

void SequencerPlugin::RenderVoices(const EventBuffer &events, unsigned frames)
{
	const bool cut = ValueAsBoolean(m_NoteCut);
	unsigned next = 0;

	for (unsigned n = 0; n < frames; ++n)
	{
		while (next < events.Count() && events.Frame(next) <= n)
			m_Voices.Apply(events.At(next++));
		for (unsigned v = 0; v < m_Voices.Count(); ++v)
		{
			const float gate = m_Voices.Gate(v);
			const float pitch = m_Voices.Get(v).Age == 0 || (cut && gate == 0) ? 0 : m_Voices.Pitch(v);

			if (v == 0)
			{
				SetOutputPitch(NoteCV, n, pitch);
				SetOutput(GateCV, n, gate);
			}
			else
			{
				m_ExtraVoices[v - 1].Pitch.Set(n, pitch / MAX_FREQ * 2 - 1);
				m_ExtraVoices[v - 1].Gate.Set(n, gate);
			}
		}
	}

	for (size_t i = 0; i < m_ExtraVoices.size(); ++i)
		{
		m_ExtraVoices[i].Gate.Stamp(m_HostInfo->FRAME);
		m_ExtraVoices[i].Pitch.Stamp(m_HostInfo->FRAME);
	}
}

SequencerPlugin::PlaybackView SequencerPlugin::PlaybackForBlock(double bpm) const
{
	PlaybackView view;
	unsigned rate;
	double tempo;
			if (!m_Sequences.empty())
	{
		const SavedSequence &seq = m_Sequences[m_Active];
		view.Count = seq.Events.size();
		view.Events = view.Count ? &seq.Events[0] : NULL;
		view.End = ClipLength(m_Active);
		rate = seq.Rate;
		tempo = m_Active ? seq.Tempo : m_OriginalTempo;
			} else
	{
		view.Count = m_Clip.Count();
		view.Events = view.Count ? &m_Clip.At(0) : NULL;
		view.End = ClipLength(0);
		rate = m_Clip.Rate();
		tempo = m_OriginalTempo;
	}

	view.FramesPerSecond = bpm && tempo ? rate * bpm / tempo : rate;
	return view;
}

void SequencerPlugin::ResetOutput() {
	m_Queued = 0;
	Event reset;
	reset.Type = Event::Reset;
	Queue(0, reset);
	m_Held[Live].clear();
	m_InputNotes.Reset();
	m_Held[Playback].clear();
	m_Tails[Live] = m_Tails[Playback] =0;
	std::memset(m_Pedal, 0, sizeof(m_Pedal));
	std::memset(m_Bend, 0, sizeof(m_Bend));
	std::fill(m_BendOwner, m_BendOwner + 16, Playback);
	m_Overflow = false;
}

void SequencerPlugin::PublishKeysDown()
{
	bool down[128] = {false};
	for (int source = Playback; source <= Live; ++source)
		for (size_t i = 0; i < m_Held[source].size(); ++i)
		{
			const Held &note = m_Held[source][i];
			if (note.KeyDown && note.Off.NoteNum >= 0 && note.Off.NoteNum < 128)
				down[note.Off.NoteNum] = true;
		}

	if (!std::memcmp(down, m_KeysDown, sizeof(down)))
		return;

	std::memcpy(m_KeysDown, down, sizeof(down));
	m_KeyCells.clear();

	for (int key =0; key < 128; ++key)
		if (down[key])
			m_KeyCells.push_back(key);
	m_AudioCH->PublishTable("KeysDown", m_KeyCells);
	m_KeyCells.reserve(128);
}

double SequencerPlugin::Speed(unsigned frame)
		{
	return AsFloat(m_Speed) * (InputExists(SpeedIn) ? 1.0 + GetInput(SpeedIn, frame) : 1.0);
		}

void SequencerPlugin::PlayBack(unsigned frame, const PlaybackView &clip, uint64_t back)
{
	if (back > m_Phase)
	{
		ReleaseAll(Playback, frame);
		SetOutput(EndOut, frame, 1);

		if (!clip.End)
		{
			m_Playing = false;
			m_Phase = 0;
			m_Next = 0;
			return;
		}

		m_Phase = clip.End - std::min<uint64_t>(clip.End, back - m_Phase);
		m_Next = 0;

		while (m_Next < clip.Count && clip.Events[m_Next].TimeStamp.Frame <= m_Phase)
			++m_Next;

	for (unsigned i = 0; i < m_Next; ++i)
		{
			if (clip.Events[i].Type != Event::NoteOn)
				continue;

			unsigned j = i + 1;
			while (j < m_Next && !(clip.Events[j].Type == Event::NoteOff && clip.Events[j].ID == clip.Events[i].ID
					&& clip.Events[j].Channel == clip.Events[i].Channel))
				++j;
			if (j == m_Next)
				Emit(Playback, frame, clip.Events[i]);
		}

		return;
	}

	m_Phase -= back;
	while (m_Next > 0 && clip.Events[m_Next - 1].TimeStamp.Frame > m_Phase)
	{
		const Event &passed = clip.Events[--m_Next];
		if (passed.Type == Event::NoteOn)
		{
			Event off = passed;
			off.Type = Event::NoteOff;
			Emit(Playback, frame, off);
		}
		else if (passed.Type == Event::NoteOff)
			for (unsigned i = m_Next; i--> 0;)
				if (clip.Events[i].Type == Event::NoteOn && clip.Events[i].ID == passed.ID
						&& clip.Events[i].Channel == passed.Channel)
				{
					Emit(Playback, frame, clip.Events[i]);
					break;
				}
	}
}

void SequencerPlugin::Execute()
{
	if (!ValueAsBoolean(m_SequenceMode) && (m_Selected || m_Active))
		UpdateProperty(m_SequenceMode.GetKey());
	EventBuffer *out = GetEventOutput(EventsOut);
	const EventBuffer *in = GetEventInput(EventsIn);
	const unsigned frames = (unsigned)m_HostInfo->BUFSIZE;

	if (!m_Recording && (!ValueAsBoolean(m_AutoRecord) || (m_LiveConnected && !in)))
		FinishNotes(0);
	if (m_LiveConnected && !in)
	{
		ReleaseAll(Live, 0);
		m_InputNotes.Reset();
	}

	m_LiveConnected = in != NULL;

	const double bpm = frames && InputExists(TempoIn) ? GetInput(TempoIn, 0) : 0;
	const bool follows = ClipTempo::Valid(bpm);
	if (follows)
	{
		m_LastTempo = bpm;
		if (!m_OriginalTempo)
			m_OriginalTempo = bpm;
		for (size_t i = 1; i < m_Sequences.size(); ++i)
			if (!m_Sequences[i].Tempo)
				m_Sequences[i].Tempo = bpm;
	}

	const bool paused = follows && !m_HostInfo->ROLLING;
	if (paused && !m_TempoPaused && m_Playing)
		ReleaseAll(Playback, 0);
	m_TempoPaused = paused;

	PlaybackView clip = PlaybackForBlock(follows ? bpm : 0);
	const double editTempo = m_Selected ? m_Sequences[m_Selected].Tempo : m_OriginalTempo;
	const double recordRate = follows && editTempo ? m_Clip.Rate() * bpm / editTempo : m_Clip.Rate();

	if (m_Chase && m_Playing)
		Chase(clip);
	m_Chase = false;
	const bool haveGate = InputExists(RecordGateIn);
	unsigned incoming = 0;

	for (unsigned n = 0; n < frames; ++n)
	{
		SetOutput(EndOut, n, 0);
		const float pitch = GetInputPitch(SequenceIn, n);
		const unsigned mode = AsUnsigned(m_TriggerMode);
		const bool select = mode == 0 ? pitch > 0 : GetInput(SequenceIn, n) > .1f;

		if ((mode == 2 && select && !m_SelectHigh) || (mode == 3 && !select && m_SelectHigh))
			Stop(n);
		else if (!m_Recording && mode != 2)
		{
			unsigned target = m_Active;
			bool start = select && !m_SelectHigh;

			if (start && mode == 0 && ValueAsBoolean(m_SequenceMode))
				for (unsigned i = 0; i < m_Sequences.size(); ++i)
					if (std::fabs(pitch - NoteTable[i]) < .01f)
					{
						target = i;
						start = true;
						break;
					}

			if (start)
			{
				const bool armed = m_Armed;
				Stop(n);
				m_Armed = armed;
				m_Active = target;
				m_Order.Select(target);
				SetUnsigned(m_PlaySequence, m_Active + 1);
				clip = PlaybackForBlock(follows ? bpm : 0);

				if (clip.End || m_Sequences.empty() || ValueAsBoolean(m_AutoRecord) || m_Armed)
					Start(false);
			}
		}

		m_SelectHigh = select;

		const bool capture = !paused && (m_Recording || (m_Playing && ValueAsBoolean(m_AutoRecord)));
		const float gate = haveGate ? GetInput(RecordGateIn, n) : 0;

		if (m_InputNotes.Changed(gate))
		{
			bool record = capture;
			const Event &cv = m_InputNotes.Edge(GetInputPitch(RecordPitchIn, n), gate, record);
			InputEvent(cv, n, record);
		}

		while (in && incoming < in->Count() && in->Frame(incoming) == n)
		{
			Event event = in->At(incoming++);
			if (m_InputNotes.Cable(event))
				InputEvent(event, n, capture);
		}

		if (m_ClipChanged)
		{
			m_ClipChanged = false;
			if (m_Selected == m_Active)
			{
				clip = PlaybackForBlock(follows ? bpm : 0);
				m_Next = 0;

				while (m_Next < clip.Count && clip.Events[m_Next].TimeStamp.Frame < m_Phase)
					++m_Next;
			}
		}

		if (m_Recording && !paused)
		{
			m_RecordFrame += m_RecordClock.Advance(recordRate, m_Rate);
			if (m_RecordFrame >= EventClip::Limit(m_Clip.Rate()))
			{
				m_RecordFrame = EventClip::Limit(m_Clip.Rate()) - 1;
				PunchOut(n);
				clip = PlaybackForBlock(follows ? bpm : 0);
				std::snprintf(m_RecordStatus, sizeof(m_RecordStatus), "Pattern length limit reached.");
			}

			if (m_Selected == m_Active)
			{
				m_Phase = m_RecordFrame;
				continue;
			}
		}

		if (!m_Playing || paused)
			continue;

		if (clip.End && m_Phase >= clip.End)
		{
			while (m_Next < clip.Count && clip.Events[m_Next].TimeStamp.Frame <= clip.End)
				Emit(Playback, n, clip.Events[m_Next++]);
			ReleaseAll(Playback, n);
			SetOutput(EndOut, n, 1);

			if (ValueAsBoolean(m_Order.Enabled) && !m_Recording)
			{
				const Playable playable = {*this};
				const int target = m_Order.Next(playable);
				if (target < 0)
				{
					m_Playing = false;
					continue;
				}

				m_Phase %= clip.End;
				m_Active = target;
				SetUnsigned(m_PlaySequence, m_Active + 1);
				clip = PlaybackForBlock(follows ? bpm : 0);
			}

			m_Phase %= clip.End;
			m_Next = 0;
		}

		const double playbackRate = clip.FramesPerSecond * Speed(n);
		if (playbackRate < 0)
		{
			PlayBack(n, clip, m_Clock.Advance(-playbackRate, m_Rate));
			continue;
		}

		while (m_Next < clip.Count && clip.Events[m_Next].TimeStamp.Frame <= m_Phase)
			Emit(Playback, n, clip.Events[m_Next++]);
		m_Phase += m_Clock.Advance(playbackRate, m_Rate);
	}

	if (m_Overflow)
		ResetOutput();

	if (out)
	{
		out->Clear(frames);
		const unsigned count = frames ? std::min<unsigned>(m_Queued, EventBuffer::Capacity) : 0;
		for (unsigned i = 0; i < count; ++i)
		{
			const Outgoing &event = m_OutputQueue[m_QueueHead];
			const unsigned offset = event.Frame > m_BlockFrame ? unsigned(event.Frame - m_BlockFrame) : 0;
			out->Append(offset, event.Value);
			m_QueueHead = (m_QueueHead + 1) % QUEUED_EVENTS;
		}

		m_Queued -= count;
		RenderVoices(*out, frames);
	}
	else
		m_Queued = 0;

	m_BlockFrame += frames;
	if (m_NotesChanged)
		ShowNotes();
	if (ValueAsBoolean(m_Follow) && m_Active != m_Selected && !m_Recording && m_Playing)
		ShowSequence(m_Active);
	SetUnsigned(m_Pattern, m_Selected);
	SetUnsigned(m_PlayPattern, m_Active);

	for (unsigned i = 0; i < PatternOrder::Capacity; ++i)
		SetSigned(m_Steps[i], m_Order.Row(i));
	SetFloat(m_PatternLength, AutoEnd(m_Selected) ? 0 : double(ClipLength(m_Selected)) / m_Clip.Rate());
	SetFloat(m_ShownEnd, double(ClipLength(m_Selected)) / m_Clip.Rate());
	PublishGrid();
	ValueSetBoolean(m_ShownAutoEnd, AutoEnd(m_Selected));
	ValueSetBoolean(m_PlayingState, m_Playing);
	ValueSetBoolean(m_RecordingState, m_Armed || m_Recording);
	SetUnsigned(m_RecordActivity, m_Recording ? (paused ? 4 : 3) : m_Armed ? 2 :
		m_Playing && !paused && ValueAsBoolean(m_AutoRecord) ? 1 : 0);
	SetFloat(m_Position, m_Recording ? double(m_RecordFrame) / m_Clip.Rate() :
		m_Selected == m_Active ? double(m_Phase) / m_Clip.Rate() : 0);
	PublishKeysDown();
}

bool SequencerPlugin::EditNote(Commands command, uint64_t start, uint64_t end)
{
	if (m_Recording)
		return false;

	NoteSpan previous;
	Event replacement;
	const bool adding = command == ADD_NOTE;
	const bool removing = command == DELETE_NOTE;
	const RollRow destination(m_Clip, m_Args.Key, m_Playing && m_Selected == m_Active ? m_Phase : 0);

	if (adding)
	{
		if (m_Clip.Count() + 2 > EditCapacity() ||
		    !m_Clip.AddNote(start, end, 0, m_Args.Key, m_Args.Velocity, replacement))
			return false;
	}
	else if (m_Args.Index < 0 || !m_Clip.EditNote(m_Args.Index, start, end, m_Args.Key,
			m_Args.Velocity, removing, previous, replacement))
		return false;

	if (m_Clip.ArrangeRows() && m_Playing && m_Selected == m_Active)
	{
		if (!adding && previous.Note.NoteNum != int(m_Args.Key) && previous.Start < m_Phase && previous.End >= m_Phase)
		{
			Event release = previous.Note;
			release.Type = Event::NoteOff;
			Emit(Playback, 0, release);
		}

		const RollRow after(m_Clip, m_Args.Key, m_Phase);
		if (!destination.Unchanged(after))
		{
			if (destination.Down)
				Emit(Playback, 0, destination.Release());
			if (after.Down)
				Emit(Playback, 0, after.Note);
	}

		return true;
	}

	if (m_Playing && m_Selected == m_Active)
	{
		const bool before = !adding && previous.Start < m_Phase && previous.End >= m_Phase;
		const bool after = !removing && start < m_Phase && end > m_Phase;
		const bool unchanged = before && after && previous.Start == start &&
			previous.Note.Frequency == replacement.Frequency && previous.Note.Volume == replacement.Volume;
		if (before && !unchanged)
		{
			Event release = previous.Note;
			release.Type = Event::NoteOff;
			Emit(Playback, 0, release);
		}

		if (after && !unchanged)
			Emit(Playback, 0, replacement);
	}

	return true;
}

void SequencerPlugin::ExecuteCommands()
{
	if (!m_AudioCH->IsCommandWaiting())
		return;

	const uint64_t start = Frames(m_Args.Start);
	const uint64_t end = Frames(m_Args.End);
	bool edited = false, moved = false;

	const Commands command = Commands(m_AudioCH->GetCommand());
	switch (command)
{
		case NONE:
			return;
		case TOGGLE_PLAY:
			if (m_Playing || m_Recording)
				Stop(0);
			else
				Start(false);
			return;
		case TOGGLE_RECORD:
			if (m_Recording)
				PunchOut(0);
			else if (m_Playing)
				Start(true);
			else
				m_Armed = !m_Armed;
			return;
		case SELECT_PATTERN:
		case PLAY_PATTERN:
			if (m_Recording || m_Args.Index < 0 || m_Args.Index >= PatternOrder::Capacity)
				return;

			EnsurePattern(m_Args.Index);
			if (command == SELECT_PATTERN || ValueAsBoolean(m_Follow))
				ShowSequence(m_Args.Index);

			if (command == PLAY_PATTERN || ValueAsBoolean(m_Follow))
			{
				m_Order.Select(m_Args.Index);
				ChoosePlayback(m_Args.Index);
			}

			return;
		case SET_STEP:
			if (!m_Recording && m_Order.Set(m_Args.Index, m_Args.Key) && m_Args.Key >= 0)
			{
				EnsurePattern(m_Args.Key);
				if (AsUnsigned(m_Order.Step) == unsigned(m_Args.Index))
					ChoosePlayback(m_Args.Key);
			}

			return;
		case COPY_PATTERN:
			if (!m_Recording)
			{
				EnsureBank();
				m_Clipboard = m_Sequences[m_Selected];
				ValueSetBoolean(m_Copied, true);
			}

			return;
		case PASTE_PATTERN:
			if (m_Recording || !ValueAsBoolean(m_Copied) || m_Clipboard.Events.size() > EditCapacity())
				return;

			EnsureBank();
			if (m_Selected == m_Active)
				ReleaseAll(Playback, 0);
			m_OverdubHeld.clear();
			m_Sequences[m_Selected] = m_Clipboard;
			ShowSequence(m_Selected);

			if (!m_Selected)
				SetFirstSettings();
			edited = true;
			break;
		case ZOOM:
			if (m_Args.Start >= .01 && m_Args.Start <= 2)
			{
				SetFloat(m_Zoom, float(m_Args.Start));
				SetFloat(m_Pixels, float(int(100 / m_Args.Start)));
}

			return;
		case SET_LENGTH:
			m_Args.Index = 1;
			EditEndpoint(m_Args.Start != 0);
			return;
		case PLAY:
			Start(false);

			break;
		case STOP:
			if (m_Playing || m_Recording || m_Armed)
				Stop(0);

			break;
		case SELECT_SEQUENCE:
		case PLAY_SEQUENCE:
			if (!m_Recording && m_Args.Index >= 1 && unsigned(m_Args.Index) <= m_Sequences.size()
			    && (m_Args.Index == 1 || ValueAsBoolean(m_SequenceMode)))
			{
				const unsigned index = m_Args.Index - 1;
				if (command == PLAY_SEQUENCE)
					ChoosePlayback(index);
				else if (index != m_Selected)
					ShowSequence(index);
			}

			return;
		case SET_END:
		case AUTO_END:
			EditEndpoint(command == SET_END);
			return;
		case SET_GRID:
			if (m_Args.Index >= NoGrid && m_Args.Index <= LastNote)
{
				EnsureBank();
				m_Sequences[m_Selected].Grid = m_Args.Index;
				PublishGrid();
			}

			return;
		case ADD_SEQUENCE:
			AddSequence();
			return;
		case DELETE_SEQUENCE:
			DeleteSequence();
			return;
		case RECORD:
			Start(true);
			break;
		case CLEAR:
			if (m_Selected == m_Active)
				ReleaseAll(Playback, 0);
			m_Recording = m_Armed = false;
			m_OverdubHeld.clear();
			FinishNotes(0);
			m_RecordStatus[0] = 0;
			m_Clip.Clear(m_Clip.Rate() ? m_Clip.Rate() : m_Rate);

			if (!m_Selected)
				m_OriginalTempo = 0;
			else
				m_Sequences[m_Selected].Tempo = 0;
			edited = true;
			break;
		case ADD_NOTE:
		case EDIT_NOTE:
		case DELETE_NOTE:
			edited = EditNote(command, start, end);
			break;
		case SET_POSITION:
			if (m_Active == m_Selected && !m_Recording && m_Args.Start >= 0)
			{
				ReleaseAll(Playback, 0);
				m_Clock.Reset();
				m_Phase = std::min(start, ClipLength(m_Selected));
				moved = true;
			}

			break;
	}

	if (m_NotesChanged)
		ShowNotes();
	if (!edited && !moved)
		return;

	if (m_Active == m_Selected)
	{
		m_Next = 0;
		while (m_Next < m_Clip.Count() && m_Clip.FrameAt(m_Next) < m_Phase)
			++m_Next;
	}

	if (edited)
		Published();
}

void SequencerPlugin::PrepareSequences()
{
	EventClip clip;
	for (size_t i = 0; i < m_Sequences.size(); ++i)
	{
		SavedSequence &seq = m_Sequences[i];
		seq.Open(clip);
		if (clip.ArrangeRows())
			seq.Capture(clip);
		std::vector<NoteSpan> notes;
		clip.Notes(notes);
		seq.ContentEnd = ContentEnd(clip, notes);
		NoteRows(clip, notes, m_Rows[i]);
	}

	SetFirstSettings();
	ShowSequence(0);
	SetUnsigned(m_SequenceCount, m_Sequences.size());
}

void SequencerPlugin::Describe(Description &d)
{
#if __cplusplus >= 201103L
	std::unique_ptr<EventClip> take;
#else
	std::auto_ptr<EventClip> take;
#endif
	if (m_Recording && m_RecordFrame > m_RecordStart)
	{
		take.reset(new EventClip);
		if (BuildTake(*take))
			take->ArrangeRows();
		else
			take.reset();
	}

	d.Value(DeviceVersion).Separator(" ");
	while (m_Patterns.size())
		m_Patterns.RemoveLast();
	const size_t count = std::max<size_t>(1, m_Sequences.size());

	for (size_t i = 0; i < count; ++i)
	{
		if (i && (i != m_Selected || !take.get()))
		{
			m_Sequences[i].AppendTo(m_Patterns);
			continue;
		}

		SavedSequence pattern;
		if (!m_Sequences.empty())
			pattern = m_Sequences[i];
		if (i == m_Selected)
			pattern.Capture(take.get() ? *take : m_Clip);
		if (!i)
		{
			pattern.Tempo = m_OriginalTempo;
			pattern.Automatic = !m_Sequences.empty() && AutoEnd(0);
			pattern.ManualEnd = m_Sequences.empty() && !AsFloat(m_Length) ? 0 : ManualEnd(0);
		}

		pattern.AppendTo(m_Patterns);
	}

	m_Patterns.Describe(d);
	m_Order.Rows.Describe(d);
	m_Order.Step.Describe(d);
	m_Order.Enabled.Describe(d);
	m_SequenceMode.Describe(d);
	DescribeSettings(d);
	d.Separator(" ");
	m_Zoom.Describe(d);

	m_Follow.Describe(d);
	if (!ValueAsBoolean(m_AutoRecord))
		m_AutoRecord.Describe(d);
	if (m_Playing)
	{
		SetUnsigned(m_ResumeSequence, m_Active);
		const unsigned rate = m_Sequences.empty() ? m_Clip.Rate() : m_Sequences[m_Active].Rate;
		SetUnsigned(m_ResumeFrame, std::min<uint64_t>(m_Phase, EventClip::Limit(rate)));
		m_ResumeSequence.Describe(d);
		m_ResumeFrame.Describe(d);
	}
}

bool SequencerPlugin::UpdateProperty(std::string name)
		{
	if (name == m_SequenceMode.GetKey() && !ValueAsBoolean(m_SequenceMode) && (m_Selected || m_Active))
	{
		Stop(0);
		ShowSequence(0);
		SetUnsigned(m_PlaySequence, 1);
		m_Active = 0;
		m_Phase = m_Next = 0;
		m_Clock.Reset();
	}

	return Device::UpdateProperty(name);
}

void SequencerPlugin::DescribeSettings(Description &d) const
{
	d.Separator(" ");
	m_Speed.Describe(d);
	d.Separator(" ");
	m_NoteCut.Describe(d);
	d.Separator(" ");
	m_RecordSnap.Describe(d);
	d.Separator(" ");
	m_TriggerMode.Describe(d);
}

void SequencerPlugin::SavedLayout(bool sequencer)
{
	static const int sequencerIn[] = {SequenceIn, SpeedIn, RecordPitchIn, RecordGateIn};
	static const int sequencerOut[] = {NoteCV, GateCV};
	std::vector<int> &in = m_PluginInfo.SavedInputs, &out = m_PluginInfo.SavedOutputs;
	in.clear();
	out.clear();
	if (sequencer)
	{
		in.assign(sequencerIn, sequencerIn + sizeof(sequencerIn) / sizeof(*sequencerIn));
		out.assign(sequencerOut, sequencerOut + sizeof(sequencerOut) / sizeof(*sequencerOut));
	}
	UpdatePluginInfoWithHost();
}

void SequencerPlugin::Apply(Description::Reader &r)
{
	if (!r.Named() || !r.HasShape(m_Patterns.GetKey()))
	{
		r.Fail();
		return;
	}

	m_Playing = m_Recording = m_Armed = false;
	ValueSetBoolean(m_RecordingState, false);
	SetUnsigned(m_RecordActivity, 0);

	if (!m_Order.Restore(r))
	{
		r.Fail();
		return;
	}

	ValueSetBoolean(m_Follow, true);
	ValueSetBoolean(m_AutoRecord, true);
	m_Follow.Restore(r);
	m_AutoRecord.Restore(r);
	SetUnsigned(m_TriggerMode, 0);
	m_TriggerMode.Restore(r);
	SavedLayout(r.Find("SEQUENCER PORTS") >= 0);
	SetFloat(m_Speed, 1);
	ValueSetBoolean(m_NoteCut, false);
	ValueSetBoolean(m_RecordSnap, false);
	m_Speed.Restore(r);
	m_NoteCut.Restore(r);
	m_RecordSnap.Restore(r);
	SetFloat(m_Zoom, 1);
	m_Zoom.Restore(r);
	SetFloat(m_Pixels, float(int(100 / std::max(.01f, std::min(2.f, AsFloat(m_Zoom))))));

	m_Sequences.clear();
	m_Selected = 0;
	PublishSelection();
	SetUnsigned(m_PlaySequence, 1);
	SetUnsigned(m_SequenceCount, 1);
	m_Active = 0;
	m_SelectHigh = false;
	ValueSetBoolean(m_SequenceMode, false);

	if (r.Failed() || !EventSequence::RestorePatterns(r, m_Patterns, m_Sequences))
	{
		r.Fail();
		return;
	}

	m_SequenceMode.Restore(r);
	const SavedSequence &first = m_Sequences.front();

	if (m_Sequences.size() == 1 && !first.Automatic && !first.ManualEnd && first.Grid == Sixteenth)
	{
		first.Open(m_Clip);
		m_OriginalTempo = first.Tempo;
		SetFloat(m_Length, 0);
		m_Sequences.clear();
	}
	else
		PrepareSequences();
	m_Playing = m_Recording = false;
	m_Phase = 0;
	m_Clock.Reset();

	if (m_BlockFrame)
		ResetOutput();
	m_Next = 0;
	if (m_Sequences.empty())
		Published();
	PublishGrid();
	if (r.Find(m_ResumeSequence.GetKey()) >= 0 || r.Find(m_ResumeFrame.GetKey())>= 0)
	{
		if (r.Find(m_ResumeSequence.GetKey()) < 0 || r.Find(m_ResumeFrame.GetKey()) < 0 ||
		    !m_ResumeSequence.Restore(r) ||
		    !m_ResumeFrame.Restore(r) || r.Failed())
		{
			r.Fail();
			return;
		}

		const unsigned active = AsUnsigned(m_ResumeSequence);
		if (active >= std::max<size_t>(1, m_Sequences.size()) ||
		    AsUnsigned(m_ResumeFrame)
				   > EventClip::Limit(m_Sequences.empty() ? m_Clip.Rate() : m_Sequences[active].Rate))
		{
			r.Fail();
			return;
		}

		Resume(active, AsUnsigned(m_ResumeFrame));
	}

}

void SequencerPlugin::Resume(unsigned active, uint64_t phase)
{
	if (active >= std::max<size_t>(1, m_Sequences.size()))
		return;

	if (!m_Sequences.empty())
	{
		m_Active = active;
		SetUnsigned(m_PlaySequence, active + 1);
		if (active != m_Selected)
			ShowSequence(active);
	}

	const PlaybackView clip = PlaybackForBlock(0);
	m_Phase = clip.End ? std::min(phase, clip.End) : phase;
	m_Clock.Reset();
	m_Next = 0;
	while (m_Next < clip.Count && clip.Events[m_Next].TimeStamp.Frame < m_Phase)
		++m_Next;
	m_Playing = true;
	m_Chase = true;
		}

void SequencerPlugin::Chase(const PlaybackView &clip)
{
	for (unsigned i = 0; i < m_Next && i < clip.Count; ++i)
	{
		const Event &on = clip.Events[i];
		if (on.Type != Event::NoteOn)
			continue;

		unsigned off = i + 1;
		while (off < clip.Count && !(clip.Events[off].Type == Event::NoteOff && clip.Events[off].ID == on.ID
				&& clip.Events[off].Channel == on.Channel))
			++off;
		if (off == clip.Count || clip.Events[off].TimeStamp.Frame > m_Phase)
			Emit(Playback, 0, on);
	}
}
