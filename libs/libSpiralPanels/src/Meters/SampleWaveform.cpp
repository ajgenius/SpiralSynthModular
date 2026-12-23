// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"
#include <climits>

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_SampleWaveform("SampleWaveform", &SampleWaveformControl::Create);

		PanelControl *SampleWaveformControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new SampleWaveformControl(panel, node));
		}

		SampleWaveformControl::SampleWaveformControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Display(NULL),
			m_Pos(-1),
			m_PlayStart(0),
			m_LoopStart(0),
			m_LoopEnd(INT_MAX),
			m_Fetched(false),
			m_Revision(0),
			m_SentPlayStart(-1),
			m_SentLoopStart(-1),
			m_SentLoopEnd(-1)
		{
			if (!SnapshotInput("sample", m_Snapshot))
				return;

			if (node.Get("pos"))
				NumberInput("pos", m_Pos);
			if (node.Get("play_start"))
				NumberInput("play_start", m_PlayStart);
			if (node.Get("loop_start"))
				NumberInput("loop_start", m_LoopStart);
			if (node.Get("loop_end"))
				NumberInput("loop_end", m_LoopEnd);

			m_Display = MakeView<SampleView>("SampleWaveform", *this, node);
			if (m_Display)
				Adopt(m_Display);
		}

		void SampleWaveformControl::RowMoved()
		{
			m_Fetched = false;
		}

		void SampleWaveformControl::Load()
		{
			if (!m_Display)
				return;

			m_Display->SetPlayPosition((long)m_Pos);

			if (m_SentPlayStart == (long)m_PlayStart && m_SentLoopStart == (long)m_LoopStart &&
				m_SentLoopEnd == (long)m_LoopEnd)
				return;

			m_Display->SetMarker(SampleView::PlayStart, (long)m_PlayStart);
			m_Display->SetMarker(SampleView::LoopStart, (long)m_LoopStart);
			m_Display->SetMarker(SampleView::LoopEnd, (long)m_LoopEnd);
			MarkersChanged();
			m_Display->Redraw();
		}

		void SampleWaveformControl::Refresh()
		{
			if (!m_Display->Displayed() || !m_Panel.Source())
				return;

			if (!m_Fetched || m_Panel.Source()->SnapshotRevision(m_Snapshot) != m_Revision)
				Reload();
		}

		void SampleWaveformControl::Reload()
		{
			if (!m_Panel.Source())
				return;

			const int revision = m_Panel.Source()->SnapshotRevision(m_Snapshot);
			if (!m_Panel.Source()->FetchFloats(m_Snapshot, m_Samples))
				return;

			m_Fetched = true;
			m_Revision = revision;

			m_Display->SetSample(m_Samples);
			m_Display->Redraw();
		}

		bool SampleWaveformControl::MarkersChanged()
		{
			const long play = m_Display->GetMarker(SampleView::PlayStart);
			const long start = m_Display->GetMarker(SampleView::LoopStart);
			const long end = m_Display->GetMarker(SampleView::LoopEnd);
			const bool changed = play != m_SentPlayStart || start != m_SentLoopStart || end != m_SentLoopEnd;
			m_SentPlayStart = play;
			m_SentLoopStart = start;
			m_SentLoopEnd = end;

			return changed;
		}

		static const PanelControl::Event Drawn = {"drawn", {"value", "text", NULL}};

		void SampleWaveformControl::DeclareEvents(std::vector<Event> &out) const
		{
			PanelControl::DeclareEvents(out);
			out.push_back(Drawn);
		}

		void SampleWaveformControl::MarkerMoved()
		{
			long position = 0;
			float value = 0;

			if (m_Display->TakeDrawn(position, value))
				Fire("drawn", value, TextOfNumber((double)position) + " " + TextOfNumber(value));

			if (MarkersChanged())
				Commit(0);
		}

		void SampleWaveformControl::SetAttribute(const std::string &attribute, double value)
		{
			if (attribute == "reload")
				Reload();
			else if (attribute == "zoom_in")
				m_Display->Zoom(true);
			else if (attribute == "zoom_out")
				m_Display->Zoom(false);
			else if (attribute == "position_marker")
				m_Display->ShowPositionMarker(value != 0);
		}

		bool SampleWaveformControl::GetAttribute(const std::string &attribute, double &value) const
		{
			if (attribute == "range_start")
				value = (double)m_Display->RangeStart();
			else if (attribute == "range_end")
				value = (double)m_Display->RangeEnd();
			else if (attribute == "play_start")
				value = (double)m_Display->GetMarker(SampleView::PlayStart);
			else if (attribute == "loop_start")
				value = (double)m_Display->GetMarker(SampleView::LoopStart);
			else if (attribute == "loop_end")
				value = (double)m_Display->GetMarker(SampleView::LoopEnd);
			else
				return false;

			return true;
		}
	}
}
