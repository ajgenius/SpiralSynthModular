// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"
#include <cmath>

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_MeterBar("MeterBar", &MeterBarControl::Create);

		PanelControl *MeterBarControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new MeterBarControl(panel, node));
		}

		MeterBarControl::MeterBarControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Meter(NULL),
			m_Feed(RequestFeed(panel, node, true)),
			m_VU(true),
			m_Bypass(false),
			m_Datum(0),
			m_Low(1),
			m_High(0)
		{
			if (!m_Feed)
			{
				panel.Report(Name() + ".samples: expected a live audio port");
				return;
			}

			m_Meter = MakeView<MeterView>("MeterBar", *this, node);
			if (!m_Meter)
				return;

			m_Meter->SetMode(true);
			Adopt(m_Meter);
		}

		MeterBarControl::~MeterBarControl()
		{
			if (m_Feed)
				m_Panel.Source()->ReleaseFeed(m_Feed);
		}

		void MeterBarControl::Reset()
		{
			m_Low = 1;
			m_High = 0;
		}

		void MeterBarControl::Load()
		{
			if (!m_Meter || !Property())
				return;

			const bool vu = Physical() != 0;

			if (vu == m_VU)
				return;

			Reset();
			m_VU = vu;
			m_Meter->SetMode(vu);
		}

		void MeterBarControl::Refresh()
		{
			if (!m_Meter || !m_Feed)
				return;

			Load();

			bool changed = false;
			for (unsigned block = 0; block < 7 && m_Feed->Take(m_Samples); ++block)
			{
				if (m_Bypass)
					continue;

				if (m_Samples.empty())
					m_Samples.push_back(0);

				for (size_t i = 0; i < m_Samples.size(); ++i)
				{
					const float sample = m_Samples[i];
					if (sample != sample)
						continue;

					m_Datum = m_VU ? std::fabs(sample) : sample;
					if (m_Low > m_High)
						m_Low = m_High = m_Datum;
					if (m_Datum < m_Low)
						m_Low = m_Datum;
					if (m_Datum > m_High)
						m_High = m_Datum;
					changed = true;
				}
			}

			if (changed)
			{
				m_Meter->SetRange(m_VU ? 0.0f : (float)m_Low, m_VU ? 1.0f : (float)m_High);
				m_Meter->SetLevel((float)m_Datum);
			}
		}

		void MeterBarControl::SetAttribute(const std::string &attribute, double value)
		{
			if (attribute == "bypass")
				m_Bypass = value != 0;
			else if (attribute == "reset")
				Reset();
		}

		bool MeterBarControl::GetAttribute(const std::string &attribute, double &value) const
		{
			if (attribute == "datum")
				value = m_Datum;
			else if (attribute == "min")
				value = m_Low <= m_High ? m_Low : 0;
			else if (attribute == "max")
				value = m_Low <= m_High ? m_High : 0;
			else
				return false;

			return true;
		}
	}
}
