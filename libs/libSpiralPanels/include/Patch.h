// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_PATCH_H
#define SPIRAL_PANELS_PATCH_H

#include "Controls.h"
#include "LevelGrid.h"
#include "NoteGrid.h"
#include <ctime>
#include <string>
#include <vector>

namespace Spiral
{
	namespace Panels
	{
		class PortsView: public virtual ControlView
		{
		public:
			virtual void SetPortCount(int column, int count, const std::string &labelFormat) = 0;
			virtual int PortCount(int column) const = 0;
			virtual void SetPort(int column, int index, const std::string &name, bool connected) = 0;
			virtual void SetRoutes(int column, int index, const std::vector<std::string> &peers, bool attached) = 0;
			virtual int ChooseRoute(int column, int index, const std::vector<std::string> &labels) = 0;
		};

		class KeysView: public virtual ControlView
		{
		public:
			virtual void SetKey(int index, bool down) = 0;
			virtual void Frame(bool focused, int firstNote, int lastNote) = 0;
			virtual bool Focused() const = 0;
			virtual void ShowNote(int note) = 0;
		};

		class RollView: public virtual ControlView
		{
		public:
			virtual void Redraw() = 0;
			virtual void Size(double &w, double &h) const = 0;
		};

		class PianoRollControl: public PanelControl
		{
		public:
			static PanelControl *Create(Panel &panel, const Spumoni::JSON &node);

			virtual void Load();
			virtual void Refresh();
			virtual void SetAttribute(const std::string &attribute, double value);
			virtual bool GetAttribute(const std::string &attribute, double &value) const;
			void DeclareEvents(std::vector<Event> &out) const;

			NoteGrid &Grid();
			bool Press(double x, double y);
			void Drag(double x, double y);
			void Release(double x, double y);
			void Cancel();
			void RemoveSelected();
			void SetSelectedVelocity(float velocity);
			void Scroll(int rows, double time);

			void ShowFrom(int lowRow, double first);
			double TimeEnd() const;
			void HoldView(bool held)
			{
				m_Held = held;
			}

			int RecordActivity() const { return m_RecordActivity; }
			int PlayheadColor() const { return m_PlayheadColor; }
			bool Marks() const { return m_Marks; }
			bool Ruler() const { return m_Ruler; }
			bool FullGrid() const { return m_FullGrid; }
			bool CursorShown() const { return m_CursorShown; }
			double End() const { return m_Grid.End; }
			double Tick() const { return m_Tick; }
			bool FixedExtent() const { return m_Extent > 0; }
			bool EditVelocity() const { return m_EditVelocity; }
			double LineStep() const { return m_ShowGrid && m_Grid.GridStep > 0 ? m_Grid.GridStep : m_AutoStep; }

		protected:
			PianoRollControl(Panel &panel, const Spumoni::JSON &node);
			void Fit();
			void Edited(NoteGrid::Outcome outcome, const GridNote &note);

			RollView *m_Roll;
			NoteGrid m_Grid;
			std::string m_Notes, m_KeysDown, m_GridTiming;
			const PanelProperty *m_Playhead, *m_Sequence, *m_GridStep, *m_ColorSource, *m_Activity;
			int m_PlayheadColor, m_RecordActivity;
			int m_ShownSequence, m_Rows;
			long m_ShownCount, m_KeysCount;
			unsigned long m_ShownRevision, m_KeysRevision;
			double m_Header;
			bool m_Held, m_Marks, m_Marking;
			const PanelProperty *m_End, *m_Cursor, *m_Scale;
			double m_RowHeight, m_Tick, m_Extent;
			bool m_EditVelocity, m_ShowGrid;
			double m_AutoStep;
			bool m_Ruler, m_FullGrid, m_CursorShown, m_AutoGrid, m_Centre, m_Centred;
			GridNote m_Follow;
			bool m_Following;
		};

		class PortListControl: public PanelControl
		{
		public:
			static PanelControl *Create(Panel &panel, const Spumoni::JSON &node);

			virtual void Load();
			virtual void Refresh();
			void Clicked(int column, int index, bool pressed);
			bool HasRouteMenu() const
			{
				return !m_Query.empty();
			}

			int PortNumber(int index) const
			{
				return m_Query.empty() ? index : index + 1;
			}

		protected:
			struct Column
			{
				const PanelProperty *Count, *NamesCount;
				std::string Label, Connections, Names, Connect, Disconnect;
				std::vector<unsigned char> Shown;
				Column(): Count(NULL), NamesCount(NULL) {}
			};

			PortListControl(Panel &panel, const Spumoni::JSON &node);
			void Read(Column &column, const Spumoni::JSON *node);
			void Sync(int index);
			void Show(int index);

			PortsView *m_Ports;
			Column m_Columns[2];
			const PanelProperty *m_Connected;
			std::string m_NamesCommand, m_RefreshCommand;
			std::string m_Routes, m_Query, m_Add, m_Remove;
			int m_PendingPort;
			unsigned m_Ticket;
			bool m_Choosing, m_MenuOpen, m_Attached;
			int m_NextRow;
			std::time_t m_NextSweep;
			void QueryRoutes(int port, bool choose);
			void RefreshOverview();
			void ReceiveRoutes();
		};

		class PianoKeysControl: public PanelControl
		{
		public:
			static PanelControl *Create(Panel &panel, const Spumoni::JSON &node);
			static bool IsBlack(int note);
			static const char *KeyMap();
			static int KeyMapSize();

			virtual void Load();
			virtual void Refresh();
			void KeyChanged(int index, bool down);
			bool ComputerKeys() const { return m_ComputerKeys; }
			bool Toggles() const { return m_Toggle; }
			int First() const { return m_First; }
			int Count() const { return m_Count; }
			int Octave() const { return m_Octave; }
			int LastMapped() const;
			void Entered();
			void Unfocused();
			void SelectOctave(int octave);
			bool Typed(char key, bool down);

		protected:
			PianoKeysControl(Panel &panel, const Spumoni::JSON &node);
			void RefreshFocus();
			void Act(bool on, int note);
			void Press(int note, bool down);
			void ReleaseKeys();

			KeysView *m_Keys;
			std::string m_On, m_Off;
			int m_First, m_Count;
			bool m_Toggle;
			std::vector<const PanelProperty *> m_Notes;
			bool m_Inverted;
			bool m_ComputerKeys;
			int m_Octave;
			std::vector<int> m_Held;
			std::string m_Status, m_StatusText;
			bool m_Framed;
			int m_FramedOctave;
		};

		class MatrixGridControl: public PanelControl
		{
		public:
			enum
			{
				Triggers = 16
			};

			static PanelControl *Create(Panel &panel, const Spumoni::JSON &node);

			virtual void Load();
			virtual void Refresh();
			virtual bool Wants(int &width, int &height);
			void DeclareEvents(std::vector<Event> &out) const;

			NoteGrid &Grid();
			int Columns() const { return m_Grid.ShownColumns(); }
			int Rows() const { return m_Grid.Rows; }
			int Step() const { return m_Step; }
			int TriggerRow() const { return m_TriggerRow; }
			bool Marking() const { return m_Marking; }
			bool HasVolume() const;
			bool HasResize() const;
			bool HasTriggers() const;
			int NoteAt(int column, int row) const;
			int EndOf(int column, int row) const;
			float VolumeAt(int column, int row) const;

			bool Press(double x, double y);
			void Drag(double x, double y);
			void Release(double x, double y);
			void Wheel(double x, double y, int steps);
			void SetVolumeAt(int column, int row, float volume);
			void StartMarking(int row);
			void MarkTo(int row);
			void EndMarking();

		protected:
			MatrixGridControl(Panel &panel, const Spumoni::JSON &node);
			void Fit();
			bool On(int column, int row) const;
			void SetCell(int column, int row, bool on);
			void SetEnd(int column, int row, int end);
			void SetVolume(int column, int row, float volume);
			void Rebuild();
			void Act(int x, int y, int on);
			void Volume(int x, int y, float volume);
			void Resize(int x, int y, int end);
			void MoveTriggers(int y);

			RollView *m_View;
			NoteGrid m_Grid;
			std::string m_Notes, m_StepChannel, m_TriggerChannel;
			const PanelProperty *m_Octave, *m_Length;
			int m_Step, m_TriggerRow;
			double m_NoteNames;
			bool m_Marking;
			std::vector<unsigned char> m_Cells, m_Volumes, m_Ends;
			GridNote m_Applied;
		};

		class StepLevelsControl: public PanelControl
		{
		public:
			static PanelControl *Create(Panel &panel, const Spumoni::JSON &node);

			virtual void Load();
			virtual void Refresh();
			virtual bool Wants(int &width, int &height);
			virtual bool ColumnMiddle(int column, int &x);
			void DeclareEvents(std::vector<Event> &out) const;

			LevelGrid &Grid();
			void Press(double x, double y);
			void Drag(double x, double y);
			void Release();
			void Nudge(double x, int steps);
			void Clear(double x);

		protected:
			struct Step
			{
				const PanelProperty *Value, *Live, *Low, *High, *Locked;
				int Waiting;
				Step(): Value(NULL), Live(NULL), Low(NULL), High(NULL), Locked(NULL), Waiting(0) {}
			};

			StepLevelsControl(Panel &panel, const Spumoni::JSON &node);
			void Act(const std::vector<int> &columns);
			double Length() const;

			RollView *m_View;
			LevelGrid m_Grid;
			const PanelProperty *m_Length, *m_LengthWired;
			Spiral::Data::ValueRule m_Playhead;
			bool m_PlayheadBound;
			double m_ColumnWidth;
			int m_First;
			std::vector<Step> m_Steps;
		};
	}
}

#endif
