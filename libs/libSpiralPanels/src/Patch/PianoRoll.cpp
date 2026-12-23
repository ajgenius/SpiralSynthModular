// SPDX-License-Identifier: GPL-2.0-or-later
#include "Patch.h"
#include "JSON.h"
#include "Panel.h"
#include "PanelControlRegistry.h"
#include "PanelProperty.h"
#include "RowSource.h"
#include <algorithm>
#include <cmath>

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_PianoRoll("PianoRoll", &PianoRollControl::Create);

		PanelControl *PianoRollControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			PianoRollControl *made = new PianoRollControl(panel, node);

			if (made->View())
				return made;

			delete made;

			return NULL;
		}

		PianoRollControl::PianoRollControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Roll(NULL),
			m_Notes(TextOf(node.Get("notes"))),
			m_KeysDown(TextOf(node.Get("keys_down"))),
			m_GridTiming(TextOf(node.Get("grid_timing"))),
			m_Playhead(panel.FindProperty(TextOf(node.Get("playhead")))),
			m_Sequence(panel.FindProperty(TextOf(node.Get("sequence")))),
			m_GridStep(NULL), m_ColorSource(NULL),
			m_Activity(NULL),
			m_PlayheadColor(-1), m_RecordActivity(0),
			m_ShownSequence(0), m_Rows((int)NumberOf(node.Get("keys"), 24)),
			m_ShownCount(-1), m_KeysCount(-1), m_ShownRevision(0), m_KeysRevision(0),
			m_Header(NumberOf(node.Get("header"), 20)),
			m_Held(false),
			m_Marks(node.Get("on") && node.Get("on")->Get("position_moved")),
			m_Marking(false),
			m_Following(false)
		{
			m_Grid.LowRow = (int)NumberOf(node.Get("low_key"), 48);
			m_Grid.Rows = m_Rows;
			m_Grid.Span = NumberOf(node.Get("span"), 4);
			if (const Spumoni::JSON *activity = node.Get("record_activity"))
			{
				m_Activity = panel.FindProperty(TextOf(activity->Get("property")));
				if (!m_Activity)
					panel.Report(Name() + ".record_activity: no such property");
			}

			const Spumoni::JSON *color = node.Get("playhead_color");

			if (color)
				m_ColorSource = panel.FindProperty(TextOf(color->Get("property")));

			const Spumoni::JSON *grid = node.Get("grid");
			if (grid && grid->GetType() == Spumoni::JSON::Object)
				m_GridStep = panel.FindProperty(TextOf(grid->Get("property")));
			m_Grid.GridStep = m_GridStep ? 0.25 : NumberOf(grid, 0.25);
			m_Grid.Gutter = NumberOf(node.Get("gutter"), 42);
			m_Grid.Header = m_Header;
			m_Grid.ClickRemoves = node.Get("click_removes") && node.Get("click_removes")->AsBool();
			m_Grid.Snap = !node.Get("snap") || node.Get("snap")->AsBool();
			m_Grid.Width = m_W;
			m_Grid.Height = m_H;
			m_End = panel.FindProperty(TextOf(node.Get("end")));
			m_Cursor = panel.FindProperty(TextOf(node.Get("cursor")));
			m_Scale = panel.FindProperty(TextOf(node.Get("pixels_per_second")));
			m_RowHeight = NumberOf(node.Get("row_height"), 0);
			m_EndTime = -1;
			m_Tick = 0;
			m_Extent = 0;
			m_EditVelocity = node.Get("edit_velocity") && node.Get("edit_velocity")->AsBool();
			m_ShowGrid = !node.Get("show_grid") || node.Get("show_grid")->AsBool();
			m_AutoStep = 0;
			m_Ruler = node.Get("ruler") && node.Get("ruler")->AsBool();
			m_FullGrid = node.Get("full_grid") && node.Get("full_grid")->AsBool();
			m_CursorShown = true;
			m_AutoGrid = node.Get("auto_grid") && node.Get("auto_grid")->AsBool();
			m_Centre = node.Get("centre_notes") && node.Get("centre_notes")->AsBool();
			m_Centred = false;
			m_Roll = dynamic_cast<RollView *>(ViewRegistry::Get().Create("PianoRoll", *this, node));

			if (m_Roll)
				Adopt(m_Roll);
		}

		NoteGrid &PianoRollControl::Grid()
		{
			Fit();

			return m_Grid;
		}

		void PianoRollControl::Fit()
		{
			if (!m_Roll)
				return;

			m_Roll->Size(m_Grid.Width, m_Grid.Height);
			const double space = std::max(0.0, m_Grid.Height - m_Header);

			if (m_RowHeight > 0)
			{
				m_Grid.Rows = std::max(1, std::min(128, (int)std::ceil(space / m_RowHeight)));
				m_Grid.Header = m_Header;
				m_Grid.Height = m_Header + m_Grid.Rows * m_RowHeight;
				m_Grid.LowRow = std::max(0, std::min(128 - m_Grid.Rows, m_Grid.LowRow));
				return;
			}

			const int row = std::max(2, (int)(space / std::max(1, m_Rows)) / 2 * 2);
			m_Grid.Rows = std::max(1, std::min(128, (int)(space / row)));
			m_Grid.Header = m_Grid.Height - m_Grid.Rows * row;
			m_Grid.LowRow = std::max(0, std::min(128 - m_Grid.Rows, m_Grid.LowRow));
		}

		void PianoRollControl::Load()
		{
			bool changed = false;
			const int sequence = m_Sequence ? int(m_Panel.Read(*m_Sequence)) : 0;
			if (m_ShownSequence != sequence)
			{
				m_Grid.Cancel();
				m_Grid.Selected = -1;
				m_Marking = false;
				m_ShownCount = -1;
				m_ShownSequence = sequence;
				m_Centred = false;
				changed = true;
			}

			const double scale = m_Scale ? m_Panel.Read(*m_Scale) : 0;

			if (scale >= 1)
			{
				Fit();
				const double span = std::max(1.0, m_Grid.Width - m_Grid.Gutter) / scale;
				int tick = (int)scale;

				while (tick < 52)
					tick *= 2;

				while (tick > 110)
					tick /= 2;

				int step = std::max(1, tick / 4);

				while (step < 6)
					step *= 2;

				if (span != m_Grid.Span || tick / scale != m_Tick)
				{
					m_Grid.Span = span;
					m_Tick = tick / scale;
					m_Extent = 1000 / scale;

					if (m_AutoGrid)
					{
						m_AutoStep = step / scale;

						if (!m_GridStep)
							m_Grid.GridStep = m_AutoStep;
					}

					changed = true;
				}
			}

			const double end = m_End ? m_Panel.Read(*m_End) : -1;
			const bool cursor = !m_Cursor || m_Panel.Read(*m_Cursor) != 0;

			if (end != m_EndTime || cursor != m_CursorShown)
			{
				m_EndTime = end;
				m_CursorShown = cursor;
				changed = true;
			}

			if (m_Playhead && !m_Marking)
			{
				const double playhead = m_Panel.Read(*m_Playhead);

				if (playhead != m_Grid.Playhead)
				{
					m_Grid.Playhead = playhead;

					if (m_Grid.Follow && !m_Grid.Dragging() && !m_Held && playhead >= 0 && m_Grid.Span > 0
							&& (playhead < m_Grid.First || playhead >= m_Grid.First + m_Grid.Span))
						m_Grid.First = std::floor(playhead / m_Grid.Span) * m_Grid.Span;

					changed = true;
				}
			}

			if (m_Activity)
			{
				const int activity = int(m_Panel.Read(*m_Activity));
				if (activity != m_RecordActivity)
				{
					m_RecordActivity = activity;
					changed = true;
				}
			}

			if (m_ColorSource)
			{
				const double value = m_Panel.Read(*m_ColorSource);
				const int rgb = value >= 0 && value <= 0xffffff ? int(value) : -1;
				if (rgb != m_PlayheadColor)
				{
					m_PlayheadColor = rgb;
					changed = true;
				}
			}

			if (!m_GridTiming.empty())
			{
				Spiral::Data::RowSource *timing = m_Panel.Rows(m_GridTiming);
				Spiral::Data::ControlValue rate, step, length;
				if (timing && timing->Count() &&
						timing->GetAt(0, timing->FindField("rate"), rate) && rate.number > 0 &&
						timing->GetAt(0, timing->FindField("step_frames"), step) && step.number >= 0 &&
						timing->GetAt(0, timing->FindField("length_frames"), length) && length.number > 0 &&
						m_Grid.SetTiming(rate.number, step.number, length.number))
					changed = true;
			}
			else if (m_GridStep)
			{
				const double step = m_Panel.Read(*m_GridStep);

				if (step >= 0 && step != m_Grid.GridStep)
				{
					m_Grid.GridStep = step;
					changed = true;
				}
			}

			Spiral::Data::RowSource *notes = m_Panel.Rows(m_Notes);

			if (notes && !m_Grid.Dragging() && (!notes->TableRevision() ||
				notes->TableRevision() != m_ShownRevision || notes->Count() != m_ShownCount))
			{
				enum { Start, End, Key, Velocity, Index, Channel, Fields };
				const int fields[Fields] = {notes->FindField("start"), notes->FindField("end"), notes->FindField("key"),
					notes->FindField("velocity"), notes->FindField("index"), notes->FindField("channel")};
				m_ShownCount = notes->Count();
				m_ShownRevision = notes->TableRevision();
				m_Grid.Notes.resize(m_ShownCount);

				for (long n = 0; n < m_ShownCount; ++n)
				{
					double values[Fields] = {0, 0, 0, 1, double(n), 0};
					for (int f = 0; f < Fields; ++f)
					{
						Spiral::Data::ControlValue cell;
						if (notes->GetAt(n, fields[f], cell))
							values[f] = cell.number;
					}

					GridNote &note = m_Grid.Notes[n];
					note.Id = note.Index = (int)values[Index];
					note.Row = (int)values[Key];
					note.Channel = (int)values[Channel];
					note.Velocity = (float)values[Velocity];
					note.Start = values[Start];
					note.End = values[End];

					if (m_Following && note.Row == m_Follow.Row && std::fabs(note.Start - m_Follow.Start) < 0.0001
							&& std::fabs(note.End - m_Follow.End) < 0.0001)
					{
						m_Grid.Selected = note.Id;
						m_Following = false;
					}
				}

				if (m_Centre && !m_Centred)
				{
					int low = 127, high = 0;

					for (size_t n = 0; n < m_Grid.Notes.size(); ++n)
					{
						low = std::min(low, m_Grid.Notes[n].Row);
						high = std::max(high, m_Grid.Notes[n].Row);
					}

					Fit();
					const int middle = m_Grid.Notes.empty() ? 60 : (low + high) / 2;
					m_Grid.LowRow = std::max(0, std::min(128 - m_Grid.Rows, middle - m_Grid.Rows / 2));
					m_Centred = !m_Grid.Notes.empty();
				}

				changed = true;
			}

			Spiral::Data::RowSource *keys = m_Panel.Rows(m_KeysDown);

			if (keys
				&& (!keys->TableRevision() || keys->TableRevision() != m_KeysRevision
					|| keys->Count() != m_KeysCount))
			{
				const int key = keys->FindField("key");
				std::vector<bool> down(128, false);
				m_KeysCount = keys->Count();
				m_KeysRevision = keys->TableRevision();

				for (long n = 0; n < m_KeysCount; ++n)
				{
					Spiral::Data::ControlValue cell;

					if (keys->GetAt(n, key, cell) && cell.number >= 0 && cell.number < 128)
						down[(int)cell.number] = true;
				}

				if (down != m_Grid.KeysDown)
				{
					m_Grid.KeysDown.swap(down);
					changed = true;
				}
			}

			if (changed)
				m_Roll->Redraw();
		}

		void PianoRollControl::Refresh()
		{
			Load();
		}

		void PianoRollControl::SetAttribute(const std::string &attribute, double value)
		{
			if (attribute == "snap")
				m_Grid.Snap = value != 0;
			else if (attribute == "follow")
				m_Grid.Follow = value != 0;
			else if (attribute == "show_playhead")
				m_Grid.ShowPlayhead = value != 0;
			else if (attribute == "click_removes")
				m_Grid.ClickRemoves = value != 0;
			else if (attribute == "show_grid")
				m_ShowGrid = value != 0;
			else if (attribute == "grid" && value >= 0)
			{
				if (m_Grid.FrameRate > 0)
					m_Grid.SetTiming(m_Grid.FrameRate, value * m_Grid.FrameRate, m_Grid.LengthFrames);
				else
					m_Grid.GridStep = value;
			}
			else if (attribute == "span" && value > 0)
				m_Grid.Span = value;
			else if (attribute == "selected_velocity")
			{
				SetSelectedVelocity((float)value);

				return;
			}
			else if (attribute == "remove_selected")
			{
				RemoveSelected();

				return;
			}
			else
				return;

			m_Roll->Redraw();
		}

		bool PianoRollControl::GetAttribute(const std::string &attribute, double &value) const
		{
			if (attribute == "snap")
				value = m_Grid.Snap;
			else if (attribute == "show_playhead")
				value = m_Grid.ShowPlayhead;
			else if (attribute == "follow")
				value = m_Grid.Follow;
			else if (attribute == "click_removes")
				value = m_Grid.ClickRemoves;
			else if (attribute == "show_grid")
				value = m_ShowGrid;
			else if (attribute == "selected_velocity")
			{
				const GridNote *note = m_Grid.Selection();
				value = note ? note->Velocity : 0;
			}
			else
				return PanelControl::GetAttribute(attribute, value);
			return true;
		}

		bool PianoRollControl::Press(double x, double y)
		{
			Fit();
			m_Centred = true;
			m_Following = false;

			if (m_Marks && y >= 0 && y < m_Grid.Header && x >= m_Grid.Gutter && x < m_Grid.Width)
			{
				m_Marking = true;
				m_Grid.Playhead = m_Grid.Snapped(m_Grid.TimeAt(x));
				m_Roll->Redraw();

				return true;
			}

			const bool used = m_Grid.Press(x, y);
			m_Roll->Redraw();

			return used;
		}

		void PianoRollControl::Drag(double x, double y)
		{
			if (!m_Grid.Dragging() && !m_Marking)
				return;

			Fit();

			if (x > m_Grid.Width - 6)
				m_Grid.First += m_Grid.Span / 32;
			else if (x < m_Grid.Gutter + 6)
				m_Grid.First = std::max(0.0, m_Grid.First - m_Grid.Span / 32);

			if (m_Marking)
				m_Grid.Playhead = m_Grid.Snapped(m_Grid.TimeAt(std::max(m_Grid.Gutter, std::min(m_Grid.Width, x))));
			else
				m_Grid.MoveTo(x, y);

			m_Roll->Redraw();
		}

		void PianoRollControl::Release(double x, double y)
		{
			if (m_Marking)
			{
				Drag(x, y);
				m_Marking = false;

				Spiral::Data::Handlers::Arguments arguments;
				arguments["position"] = Spiral::Data::ControlValue(m_Grid.Playhead);
				Fire("position_moved", arguments);

				return;
			}

			Fit();
			GridNote note;
			const NoteGrid::Outcome outcome = m_Grid.Release(x, y, note);
			m_Roll->Redraw();
			Edited(outcome, note);
		}

		void PianoRollControl::Cancel()
		{
			m_Marking = false;
			m_Grid.Cancel();
			m_Roll->Redraw();
		}

		void PianoRollControl::RemoveSelected()
		{
			GridNote note;

			if (m_Grid.RemoveSelected(note))
				Edited(NoteGrid::Removed, note);
		}

		void PianoRollControl::SetSelectedVelocity(float velocity)
		{
			const GridNote *note = m_Grid.Selection();
			if (!note || m_Grid.Dragging())
				return;

			GridNote changed = *note;
			changed.Velocity = std::max(0.0f, std::min(1.0f, velocity));
			Edited(NoteGrid::Changed, changed);
		}

		void PianoRollControl::ShowFrom(int lowRow, double first)
		{
			m_Grid.LowRow = std::max(0, std::min(128 - m_Grid.Rows, lowRow));
			m_Grid.First = std::max(0.0, first);
			m_Roll->Redraw();
		}

		double PianoRollControl::TimeEnd() const
		{
			if (m_Extent > 0)
				return std::max(std::max(m_Extent, m_EndTime), m_Grid.First + m_Grid.Span);

			double last = std::max(0.0, m_Grid.Playhead);

			for (size_t i = 0; i < m_Grid.Notes.size(); ++i)
				last = std::max(last, m_Grid.Notes[i].End);

			return std::max(m_Grid.First, std::max(last, m_Grid.Span));
		}

		void PianoRollControl::Scroll(int rows, double time)
		{
			m_Centred = true;
			m_Grid.LowRow = std::max(0, std::min(128 - m_Grid.Rows, m_Grid.LowRow + rows));
			m_Grid.First = std::max(0.0, m_Grid.First + time * m_Grid.Span);
			m_Roll->Redraw();
		}

		void PianoRollControl::Edited(NoteGrid::Outcome outcome, const GridNote &note)
		{
			Spiral::Data::Handlers::Arguments arguments;
			arguments["index"] = Spiral::Data::ControlValue((double)note.Index);
			arguments["start"] = Spiral::Data::ControlValue(note.Start);
			arguments["end"] = Spiral::Data::ControlValue(note.End);
			arguments["key"] = Spiral::Data::ControlValue((double)note.Row);
			arguments["velocity"] = Spiral::Data::ControlValue((double)note.Velocity);

			if (outcome == NoteGrid::Added)
				Fire("note_added", arguments);
			else if (outcome == NoteGrid::Changed)
			{
				m_Follow = note;
				m_Following = true;
				Fire("note_changed", arguments);
			}
			else if (outcome == NoteGrid::Removed)
				Fire("note_removed", arguments);
		}

		void PianoRollControl::DeclareEvents(std::vector<Event> &out) const
		{
			static const Event added = {"note_added", {"start", "end", "key", "velocity", NULL}};
			static const Event changed = {"note_changed", {"index", "start", "end", "key", "velocity", NULL}};
			static const Event removed = {"note_removed", {"index", NULL}};
			static const Event moved = {"position_moved", {"position", NULL}};
			PanelControl::DeclareEvents(out);
			out.push_back(added);
			out.push_back(changed);
			out.push_back(removed);
			out.push_back(moved);
		}
	}
}
