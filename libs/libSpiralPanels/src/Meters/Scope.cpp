// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_Scope("Scope", &ScopeControl::Create);

		PanelControl *ScopeControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new ScopeControl(panel, node));
		}

		ScopeControl::ScopeControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Trace(NULL),
			m_Feed(RequestFeed(panel, node, false)),
			m_Attenuation(NumberOf(node.Get("attenuation"), 0)),
			m_TimeBase(NumberOf(node.Get("time_base"), 1))
		{
			if (!m_Feed)
			{
				panel.Report(Name() + ".samples: expected a live audio port");
				return;
			}

			m_Trace = MakeView<TraceView>("Scope", *this, node);
			if (!m_Trace)
				return;

			if (node.Get("time_base"))
				NumberInput("time_base", m_TimeBase);
			if (node.Get("attenuation"))
				NumberInput("attenuation", m_Attenuation);
			Adopt(m_Trace);
			Load();
		}

		ScopeControl::~ScopeControl()
		{
			if (m_Feed)
				m_Panel.Source()->ReleaseFeed(m_Feed);
		}

		void ScopeControl::Load()
		{
			if (!m_Trace)
				return;

			m_Trace->SetTimeBase(m_TimeBase);
			m_Trace->SetAttenuation(m_Attenuation);
		}

		void ScopeControl::Refresh()
		{
			if (m_Trace && m_Feed && m_Feed->Take(m_Samples))
				m_Trace->SetSamples(m_Samples);
		}

		void ScopeControl::SetAttribute(const std::string &attribute, double value)
		{
			if (!m_Trace)
				return;

			if (attribute == "attenuation")
			{
				m_Attenuation = value;
				m_Trace->SetAttenuation(value);
			}
			else if (attribute == "time_base")
			{
				m_TimeBase = value;
				m_Trace->SetTimeBase(value);
			}
		}

		bool ScopeControl::GetAttribute(const std::string &attribute, double &value) const
		{
			if (attribute == "attenuation")
				value = m_Attenuation;
			else if (attribute == "time_base")
				value = m_TimeBase;
			else
				return false;

			return true;
		}
	}
}
