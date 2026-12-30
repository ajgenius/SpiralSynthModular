// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_NOTE_GRID_H
#define SPIRAL_PANELS_NOTE_GRID_H

#include <string>
#include <vector>

namespace Spiral
{
	namespace Panels
	{
		struct GridNote
		{
			int Id, Index, Row, Channel;
			double Start, End;
			float Velocity;
			bool Closed;
			GridNote(): Id(-1), Index(-1), Row(0), Channel(0), Start(0), End(0), Velocity(1), Closed(true) {}
		};

		class NoteGrid
		{
		public:
			enum Drag
			{
				None,
				Move,
				ResizeStart,
				ResizeEnd,
				Create,
				Level
			};

			enum Outcome
			{
				Nothing,
				Added,
				Changed,
				Removed
			};

			NoteGrid();

			double Width, Height, Gutter, Header;
			int LowRow, Rows, TotalRows, TotalColumns;
			double First, Span, End, Pitch, GridStep;
			double FrameRate, StepFrames, LengthFrames;
			bool ShowPlayhead, Follow;
			bool Snap, Editable, Toggle, ClickRemoves, Movable, Resizable, VelocityDrag;
			double Playhead;
			std::vector<GridNote> Notes;
			std::vector<bool> KeysDown;
			int Selected;

			void ShowRow(int lowest);
			void SetSize(double width, double height);
			double FitColumns(int columns, double room, double widest);
			int ShownColumns() const { return Pitch > 0 ? (int)Span : TotalColumns; }
			bool PastEnd(double time) const { return End >= 0 && time >= End; }
			double RowHeight() const;
			bool SetTiming(double rate, double step, double length);
			double X(double time) const;
			double TimeAt(double x) const;
			int RowAt(double y) const;
			int ColumnAt(double x) const;
			double RowY(int row) const;
			double Snapped(double time) const;
			int HitNote(double x, double y) const;
			bool Visible(const GridNote &note) const;
			std::vector<double> GridLines(int most, double step) const;
			void KeySpan(int row, double &top, double &bottom) const;
			bool KeyDown(int row) const;

			bool Press(double x, double y);
			void MoveTo(double x, double y);
			Outcome Release(double x, double y, GridNote &result);
			void Cancel();
			bool Dragging() const
			{
				return m_Drag != None;
			}

			Drag Mode() const { return m_Drag; }
			const GridNote &Draft() const { return m_Draft; }
			const GridNote &Original() const { return m_Original; }
			const GridNote *Selection() const;
			bool RemoveSelected(GridNote &result) const;

			static std::string NoteName(int row);
			static bool IsAccidental(int row);

		private:
			Drag m_Drag;
			GridNote m_Original, m_Draft;
			double m_PressX, m_PressY, m_PressTime;
			int m_PressRow;
			bool m_Moved;
		};
	}
}

#endif
