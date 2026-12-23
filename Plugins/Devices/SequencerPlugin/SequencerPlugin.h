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
#include "ThreadCompatibility.h"
#include "PatternSource.h"

#ifndef SeqPLUGIN
#define SeqPLUGIN

const int NUM_PATTERNS = 16;

class SequencerPlugin : public Spiral::Core::Device, public PatternSource
{
public:
	SequencerPlugin();
	virtual ~SequencerPlugin() {}

	virtual PluginInfo &Initialise(const HostInfo *Host);
	void Describe(Spiral::Core::Description &state);
	void Apply(Spiral::Core::Description::Reader &reader);
	virtual void Execute();


	void ExecuteCommands();
	void SetPattern(int n);

	bool Read(Snapshot &out) {
		SSMCompat::Lock lock(m_Exchange);
		out.time=m_View.time;
		if (out.revision == m_View.revision)
			return false;

		out=m_View;
		return true;
	}

	void Edit(int pattern, int index, const Note &note) {
		SSMCompat::Lock lock(m_Exchange);
		const EditNote edit = { pattern, index, note, false };
		m_Edits.push_back(edit);
	}

	void Erase(int pattern, int index) {
		SSMCompat::Lock lock(m_Exchange);
		const EditNote edit = { pattern, index, Note(0,0,0,0), true };
		m_Edits.push_back(edit);
	}
private:
	struct EditNote
	{
		int pattern, index;
		Note note;
		bool erase;
	};
	SSMCompat::Mutex m_Exchange;
	std::vector<EditNote> m_Edits;
	Snapshot m_View;
	Pattern m_Eventmap[NUM_PATTERNS];
	unsigned m_Revision;
	bool m_Update;
	int m_InPattern;
	float m_Value;
	void Publish();
	void ApplyEdits();
	void ApplyEdits(std::vector<EditNote> &edits);
	void Show();
	std::vector<EditNote> m_PanelEdits;
	std::vector<double> m_Rows;
	unsigned m_Shown=0;
	float m_NoteStart=0, m_NoteEnd=0, m_NoteKey=0, m_NoteIndex=0;
	float m_ShowPattern=0, m_ShowLength=10, m_ShowSpeed=1, m_ShowZoom=1, m_ShowPixels=100;
	float m_ShowTime=0;
	bool m_ShowUpdate=true, m_ShowCut=false;

	Spiral::Core::FloatProperty  m_Time;
	Spiral::Core::FloatProperty  m_Length;
	Spiral::Core::FloatProperty  m_SpeedMod;
	Spiral::Core::ToggleProperty m_Loop;
	Spiral::Core::ToggleProperty m_NoteCut;
	Spiral::Core::SignedProperty m_CurrentPattern;

	// m_Eventmap as properties, one row a pattern, filled when saved or loaded
	enum { TYPE, ZOOM_LEVEL, GRID_X, GRID_Y, PIXELS, BEGIN, END, POSITION, LAST, BAR, BEATS, NOTES };
	Spiral::Core::VectorProperty m_Patterns;
	void PatternsFromMaps();

	float m_CurrentNoteCV;
	float m_CurrentTriggerCV;
	int   m_SoundingNote;
	bool  m_InNoteDown;
	int   m_InNoteID;
	float m_InNoteTime;
	bool  m_Triggered;
};

#endif
