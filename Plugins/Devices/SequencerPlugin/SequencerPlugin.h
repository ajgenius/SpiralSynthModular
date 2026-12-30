// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SEQUENCER_PLUGIN_H
#define SEQUENCER_PLUGIN_H

#include "Device.h"
#include "PatternOrder.h"
#include "SequencerInput.h"
#include "VoicePool.h"
#include "ClipTempo.h"
#include <memory>
#include "Event.h"
#include "EventVoices.h"
#include "ScoreProperty.h"
#include <stdint.h>
#include <vector>

class SequencerPlugin : public Spiral::Core::Device,
						public VoiceOutputSource,
						public FirstVoiceInput,
						public LiveAudioFormat
{
public:
	SequencerPlugin();
	virtual ~SequencerPlugin();

	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void ExecuteCommands();
	virtual void Describe(Spiral::Core::Description &d);
	virtual bool UpdateProperty(std::string name);
	virtual void SetVoice(SpiralPlugin *, unsigned, unsigned voices);
	virtual Sample *VoiceOutput(unsigned port, unsigned voice);
	virtual void ChangeAudioFormat();
	virtual void Apply(Spiral::Core::Description::Reader &r);

	enum { NoGrid = -1, Sixteenth = 3, LastNote = 5 };

	enum Commands
	{
		NONE,
		PLAY,
		STOP,
		RECORD,
		CLEAR,
		ADD_NOTE,
		EDIT_NOTE,
		DELETE_NOTE,
		SET_POSITION,
		SELECT_SEQUENCE,
		PLAY_SEQUENCE,
		ADD_SEQUENCE,
		DELETE_SEQUENCE,
		SET_END,
		AUTO_END,
		SET_GRID,
		SELECT_PATTERN,
		PLAY_PATTERN,
		SET_STEP,
		COPY_PATTERN,
		PASTE_PATTERN,
		SET_LENGTH,
		TOGGLE_RECORD,
		TOGGLE_PLAY,
		ZOOM
	};

	enum
	{
		MAX_HELD = 1024
	};

	enum
	{
		NOTE_START,
		NOTE_END,
		NOTE_KEY,
		NOTE_VELOCITY,
		NOTE_INDEX,
		NOTE_CHANNEL,
		NOTE_CELLS
	};

	const Spiral::Core::EventClip &Clip() const { return m_Clip; }
	bool Playing() const { return m_Playing; }
	bool Recording() const { return m_Recording; }

private:
	enum Source { Playback, Live };
	enum Input { SequenceIn, TempoIn, SpeedIn, EventsIn, RecordPitchIn, RecordGateIn, InputCount };
	enum Output { EventsOut, NoteCV, GateCV, EndOut, OutputCount };

	struct Held
	{
		int InputID;
		bool KeyDown;
		Spiral::Core::Event Off;
	};

	enum { MAX_PEDAL_TAILS = 256, QUEUED_EVENTS = MAX_HELD * 6 };

	struct Outgoing
	{
		uint64_t Frame;
		Spiral::Core::Event Value;
	};

	struct Args
	{
		int Index, Key;
		float Velocity;
		double Start, End;
	};

	bool m_Chase;
	void Resume(unsigned active, uint64_t phase);
	typedef Spiral::Core::EventSequence SavedSequence;
	std::vector<double> m_Rows[16];
	PatternOrder m_Order;
	SavedSequence m_Clipboard;
	Spiral::Core::SignedProperty m_Steps[16];
	Spiral::Core::UnsignedProperty m_Pattern, m_PlayPattern;
	Spiral::Core::FloatProperty m_PatternLength;
	Spiral::Core::ToggleProperty m_Copied, m_Follow, m_AutoRecord;
	void EnsurePattern(unsigned index);
	std::vector<SavedSequence> m_Sequences;
	Spiral::Core::ListProperty m_Patterns;
	Spiral::Core::ToggleProperty m_SequenceMode;
	Spiral::Core::UnsignedProperty m_TriggerMode;
	Spiral::Core::UnsignedProperty m_ViewSequence, m_PlaySequence, m_SequenceCount, m_ViewRevision;
	unsigned m_Selected, m_Active;
		bool m_SelectHigh;
	Spiral::Core::EventVoices m_Voices;
	struct VoiceCV
	{
		Sample Pitch, Gate;
	};
	std::vector<VoiceCV> m_ExtraVoices;

	struct PlaybackView
	{
		const Spiral::Core::Event *Events;
		unsigned Count;
		uint64_t End;
		double FramesPerSecond;
	};

	PlaybackView PlaybackForBlock(double bpm) const;
	void Chase(const PlaybackView &clip);
	void ResetOutput();
	void SizeVoiceBuffers();
	void RenderVoices(const Spiral::Core::EventBuffer &events, unsigned frames);
	void ShowSequence(unsigned index);
	void PublishSelection();
	void ChoosePlayback(unsigned index);
	void EnsureBank();
	void AddSequence();
	void EditEndpoint(bool setTime);
	bool EditNote(Commands command, uint64_t start, uint64_t end);
	void DeleteSequence();
	unsigned EditCapacity() const;
	static void NoteRows(const Spiral::Core::EventClip &clip, const std::vector<Spiral::Core::NoteSpan> &notes,
		std::vector<double> &cells);
	void ShowRows(const std::vector<double> &rows);
	void SetFirstLength();
	void SavedLayout(bool sequencer);
	void SetFirstSettings();
	float m_ImportedLength;
	void PrepareSequences();
	uint64_t ManualEnd(unsigned index) const;
	bool AutoEnd(unsigned index) const;
	uint64_t ClipLength(unsigned index) const;

	struct Playable
	{
		const SequencerPlugin &sequence;

		bool operator()(unsigned i) const
		{
			return i < sequence.m_Sequences.size() && sequence.ClipLength(i);
		}
	};
	void Start(bool record);
	void PunchOut(unsigned frame);
	void FinishNotes(unsigned frame);
	void Stop(unsigned frame);
	void Queue(unsigned frame, const Spiral::Core::Event &value);
	void Emit(Source source, unsigned frame, const Spiral::Core::Event &event);
	int NextID();
	void RestoreBend(Source source, unsigned frame, int channel, bool reset);
	void ReleaseAll(Source source, unsigned frame);
	void QueuePedal(unsigned frame, int channel, float value);
	void QueueRelease(unsigned frame, const Spiral::Core::Event &off);
	void ReleaseTail(Source source, unsigned frame);
	void ReleaseNotes(Source source, unsigned frame, int channel, bool keysToo);
	void Pedal(Source source, unsigned frame, const Spiral::Core::Event &event);
	float OutputPedal(int channel) const;
	void InputEvent(const Spiral::Core::Event &event, unsigned frame, bool record);
	bool MergeRecording();
	bool BuildTake(Spiral::Core::EventClip &merged) const;
	void Published();
	void CaptureClip();
	void ShowNotes();
	void PublishKeysDown();
	void DescribeSettings(Spiral::Core::Description &d) const;
	double Speed(unsigned frame);
	void PlayBack(unsigned frame, const PlaybackView &clip, uint64_t back);
	uint64_t Frames(double seconds) const;
	Spiral::Core::EventClip m_Clip;
	Spiral::Core::EventClip m_Take;
	Spiral::Core::UnsignedProperty m_ResumeSequence;
	Spiral::Core::UnsignedProperty m_ResumeFrame;
	char m_RecordStatus[80];
	Spiral::Core::UnsignedProperty m_RecordActivity;
	Spiral::Core::ToggleProperty m_PlayingState, m_RecordingState, m_NoteCut;

	struct HeldNote
	{
		Spiral::Core::Event On;
		uint64_t Start;
	};

	std::vector<HeldNote> m_OverdubHeld;
	SequencerInput m_InputNotes;
	bool m_ClipChanged;
	bool m_NotesChanged;
	void OverdubEvent(const Spiral::Core::Event &event, unsigned frame);
	Spiral::Core::FloatProperty m_Length, m_Position, m_ShownEnd, m_Speed, m_ShownGrid;
	Spiral::Core::SignedProperty m_ShownGridNote;
	Spiral::Core::ToggleProperty m_RecordSnap;
	Spiral::Core::FloatProperty m_Zoom, m_Pixels;
	double m_LastTempo;
	double SequenceTempo(unsigned index) const;
	double m_GridTiming[3];
	double StepFrames() const;
	void PublishGrid();
	double GridFrames() const;
	Spiral::Core::ToggleProperty m_ShownAutoEnd;
	Spiral::Core::UnsignedProperty m_NoteCount;
	Args m_Args;
	std::vector<Held> m_Held[2];
	unsigned m_Tails[2];

	float m_Pedal[2][16], m_Bend[2][16];
	Source m_BendOwner[16];
	bool m_LiveConnected;
	Outgoing *m_OutputQueue;
	unsigned m_Queued, m_QueueHead;
	uint64_t m_BlockFrame;
	bool m_Overflow;
	bool m_Playing, m_Recording, m_Armed;
	uint64_t m_Phase, m_RecordStart, m_RecordFrame;
	ClipTempo m_RecordClock;
	ClipTempo m_Clock;
	double m_OriginalTempo;
	bool m_TempoPaused;
	unsigned m_Next;
	int m_NextID;
	bool m_IDWrapped;
	unsigned m_Rate;
	bool m_KeysDown[128];
	std::vector<double> m_KeyCells;
};

#endif
