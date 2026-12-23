// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"
#include <algorithm>

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_LoopWaveform("LoopWaveform", &LoopWaveformControl::Create);

		PanelControl *LoopWaveformControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new LoopWaveformControl(panel, node));
		}

		LoopWaveformControl::LoopWaveformControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Loop(NULL),
			m_Pos(0),
			m_Span(-1),
			m_WaveSize(1),
			m_LengthShare(1),
			m_BoundPosition(node.Get("pos") != NULL),
			m_BoundSpan(node.Get("span") != NULL),
			m_TriggerRows(NULL),
			m_ChannelField(-1),
			m_TimeField(-1),
			m_Capacity(0),
			m_Fetched(false),
			m_Revision(0)
		{
			if (!SnapshotInput("sample", m_Snapshot))
				return;

			if (m_BoundPosition)
				NumberInput("pos", m_Pos);
			if (m_BoundSpan)
				NumberInput("span", m_Span);

			if (const Spumoni::JSON *triggers = node.Get("triggers"))
			{
				const char *names[] = {"channel", "time"};
				int fields[2];

				m_TriggerRows = panel.Rows(TextOf(triggers->Get("source")));
				m_NewTriggerCommand = TextOf(triggers->Get("new"));

				if (m_TriggerRows)
					m_Capacity = panel.PointColumns(*m_TriggerRows, *triggers, names, fields, 2, false);

				if (!m_Capacity || triggers->Get("source")->GetType() != Spumoni::JSON::String ||
					triggers->Size() != (m_NewTriggerCommand.empty() ? 3u : 4u) ||
					(triggers->Get("new") && triggers->Get("new")->GetType() != Spumoni::JSON::String))
				{
					panel.Report(Name() + ".triggers: expected a counted source with writable channel and time fields");
					return;
				}

				m_ChannelField = fields[0];
				m_TimeField = fields[1];
			}

			m_Loop = MakeView<LoopView>("LoopWaveform", *this, node);

			if (m_Loop)
				Adopt(m_Loop);
		}

		void LoopWaveformControl::Load()
		{
			ShowLength();
		}

		void LoopWaveformControl::ShowLength()
		{
			const int size = (int)m_Samples.size();
			const int length = m_BoundSpan ? (int)std::max(0.0, std::min((double)size, m_Span)) :
				(size ? std::max(1, (int)(size * m_LengthShare)) : 0);

			if (m_Loop->Length() != length)
				m_Loop->SetLength(length);

			if (!m_BoundPosition && m_Pos >= length)
				m_Pos = 0;
			m_Loop->SetPosition((float)m_Pos);
		}

		void LoopWaveformControl::Refresh()
		{
			if (!m_Fetched || (m_Panel.Source() && m_Panel.Source()->SnapshotRevision(m_Snapshot) != m_Revision))
				Reload();

			SyncTriggers();
		}

		void LoopWaveformControl::Reload()
		{
			if (!m_Panel.Source())
				return;

			const int revision = m_Panel.Source()->SnapshotRevision(m_Snapshot);
			if (!m_Panel.Source()->FetchFloats(m_Snapshot, m_Samples))
				return;

			m_Fetched = true;
			m_Revision = revision;
			m_Loop->SetData(m_Samples);
			ShowLength();
			m_Loop->Redraw();
		}

		void LoopWaveformControl::SyncTriggers()
		{
			if (!m_TriggerRows)
				return;

			const long count = m_TriggerRows->Count();

			while (!m_Appends.empty() && m_Appends.front() < count)
			{
				const long id = m_Appends.front();

				m_TriggerRows->SetAt(id, m_ChannelField, Spiral::Data::ControlValue((double)(id < 8 ? id : 7)));
				m_TriggerRows->SetAt(id, m_TimeField, Spiral::Data::ControlValue(0.0));
				m_Appends.erase(m_Appends.begin());
			}

			long row = 0;

			for (; row < count; ++row)
			{
				Spiral::Data::ControlValue channel, time;

				if (!m_TriggerRows->GetAt(row, m_ChannelField, channel)
					|| !m_TriggerRows->GetAt(row, m_TimeField, time))
					break;

				m_Loop->SetTrigger((int)row, (int)channel.number, (float)time.number * 360.0f);
			}

			m_Loop->TrimTriggers((int)row);
		}

		void LoopWaveformControl::NewTrigger()
		{
			if (!m_TriggerRows || m_NewTriggerCommand.empty())
				return;

			const long id = m_Appends.empty() ? m_TriggerRows->Count() : m_Appends.back() + 1;

			if (id >= (long)m_Capacity)
				return;

			std::vector<std::string> args;

			args.push_back(TextOfNumber(id));
			args.push_back(TextOfNumber(id < 8 ? id : 7));
			args.push_back(TextOfNumber(0));

			if (m_Panel.Command(m_NewTriggerCommand, args))
				m_Appends.push_back(id);
		}

		void LoopWaveformControl::TriggerMoved(int id, int channel, float angle)
		{
			if (!m_TriggerRows || m_Panel.Loading() || id < 0 || id >= m_TriggerRows->Count())
				return;

			m_TriggerRows->SetAt(id, m_ChannelField, Spiral::Data::ControlValue((double)channel));
			m_TriggerRows->SetAt(id, m_TimeField, Spiral::Data::ControlValue((double)(angle / 360.0f)));
		}

		static const PanelControl::Event MovedEvent = {"moved", {"value", "text", NULL}};
		static const PanelControl::Event SoughtEvent = {"sought", {"value", "text", NULL}};

		void LoopWaveformControl::DeclareEvents(std::vector<Event> &out) const
		{
			PanelControl::DeclareEvents(out);
			out.push_back(MovedEvent);
			out.push_back(SoughtEvent);
		}

		void LoopWaveformControl::Moved(int samples)
		{
			Fire("moved", samples);
		}

		void LoopWaveformControl::Sought(int sample)
		{
			if (!m_BoundPosition)
				m_Pos = sample;

			Fire("sought", sample);
		}

		void LoopWaveformControl::SetAttribute(const std::string &attribute, double value)
		{
			if (attribute == "reload")
				Reload();
			else if (attribute == "select_all")
				m_Loop->SelectAll();
			else if (attribute == "new_trigger")
				NewTrigger();
			else if (attribute == "wave_size")
			{
				m_WaveSize = value;
				m_Loop->SetWaveSize((float)value);
				m_Loop->Redraw();
			}
			else if (attribute == "length")
			{
				m_LengthShare = std::max(0.0, std::min(1.0, value));
				ShowLength();
				m_Loop->Redraw();
			}
		}

		bool LoopWaveformControl::GetAttribute(const std::string &attribute, double &value) const
		{
			if (attribute == "range_start")
				value = (double)m_Loop->RangeStart();
			else if (attribute == "range_end")
				value = (double)m_Loop->RangeEnd();
			else if (attribute == "wave_size")
				value = m_WaveSize;
			else if (attribute == "length")
				value = m_Samples.empty() ? 1 : (double)m_Loop->Length() / (double)m_Samples.size();
			else
				return false;

			return true;
		}
	}
}
