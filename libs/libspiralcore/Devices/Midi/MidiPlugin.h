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

#include "Device.h"
#include "Midi.h"
#include "VoicePool.h"
#include "EventVoices.h"

namespace Spiral
{
namespace Core
{
	class MidiEvent;
	class MidiNoteOutput;
}
}

#ifndef OscillatorPLUGIN
#define OscillatorPLUGIN

class MidiPlugin : public Spiral::Core::Device,
				   public VoiceOutputSource,
				   public LiveAudioFormat,
				   public MusicalInputListener,
				   public Spiral::Core::MidiRoutable
{
public:
	MidiPlugin();
	static const Spiral::Core::DeviceClass &Class();
	virtual ~MidiPlugin();

	virtual PluginInfo& Initialise(const HostInfo *Host);
	virtual void 		Execute();
	virtual void SetVoice(SpiralPlugin *first, unsigned voice, unsigned voices);
	virtual Sample *VoiceOutput(unsigned port, unsigned voice);
	virtual void Reset();
	virtual void ChangeAudioFormat();
	virtual void        ExecuteCommands();
	virtual Spiral::Core::MidiRoute Route() const { return m_Route; }
	virtual void SetRoute(const Spiral::Core::MidiRoute &route);
	virtual std::vector<std::string> MidiPorts(bool output)
	{
		return m_Endpoint->Ports(output);
	}

	virtual void	    Describe(Spiral::Core::Description &d);
	virtual void	    Apply(Spiral::Core::Description::Reader &r);

	// has to be defined in the plugin

	int GetDeviceNum()
	{
		return AsSigned(m_DeviceNum);
	}

	bool GetNoteCut()
	{
		return AsBoolean(m_NoteCut);
	}

	bool GetContinuousNotes()
	{
		return AsBoolean(m_ContinuousNotes);
	}

	enum GUICommands{NONE,ADDCONTROL,DELCONTROL};
	struct GUIArgs
	{
		int s;
		char Name[256];
	};

private:
	GUIArgs m_GUIArgs;

	char m_Status[256];
	char m_Mapped[1024];
	long m_StatusAge;
	void TellStatus();
	void TellMapped();

	void AddControl(int s,const std::string &Name);
	void DeleteControl();

	void PlacePortTypes();

	void RenderVoices(const Spiral::Core::EventBuffer &events, bool attack);
	Spiral::Core::EventVoices m_Voices;
	struct VoiceCV
	{
		Sample Pitch, Gate;
	};
	std::vector<VoiceCV> m_ExtraVoices;
	void ClearVoiceOutputs();
	void ClearMonoNotes();
	bool UpdateMonoNotes(const Spiral::Core::MidiEvent &event);
	void ResizeVoiceOutputs();
	Spiral::Core::MidiRoute m_Route;
	Spiral::Core::MidiDevice *m_Endpoint;
	Spiral::Core::MidiInputReader m_InputReader;
	Spiral::Core::MidiNoteOutput *m_Playback;
	virtual void MusicalInputChanged(unsigned port);
	void SendEvents();
	void ProcessCVOutput(int channel);
	void ReleaseOutputNote();
	void ReceiveEvent(const Spiral::Core::MidiEvent &In);

	Spiral::Core::SignedProperty m_DeviceNum;

	float m_NoteLevel;
	float m_TriggerLevel;
	float m_PitchBendLevel;
	float m_ChannelPressureLevel;
	float m_AfterTouchLevel;
	float m_ControlLevel[128];
	Spiral::Core::ToggleProperty  m_NoteCut;
	Spiral::Core::ToggleProperty  m_ContinuousNotes;
	Spiral::Core::ToggleProperty  m_VoiceLanes;

	struct MonoKey
	{
		uint64_t Order;
		float Level;
		bool Down;
	} m_MonoKeys[128];
	uint64_t m_MonoOrder;
	bool m_Sustain, m_LastVoiceLanes;
	int	  m_CurrentNote;

	struct Held
	{
		int ID;
		int Key;
	} m_Held[1024];
	int m_NextID;
	int m_LastChannel;
	int m_OutNote, m_OutChannel;
	bool m_ResetEvents;

	static int m_RefCount;
	static bool m_OpenedDevice;

	Spiral::Core::VectorProperty m_Controls;
	Spiral::Core::SignedProperty &Control(int n)
	{
		return *(Spiral::Core::SignedProperty *)(*(Spiral::Core::VectorProperty *)m_Controls[n])[0];
	}

	Spiral::Core::StringProperty &ControlName(int n)
	{
		return *(Spiral::Core::StringProperty *)(*(Spiral::Core::VectorProperty *)m_Controls[n])[1];
	}
};

#endif
