// SPDX-License-Identifier: GPL-2.0-or-later
#include "Meters.h"
#include "ControlSupport.h"
#include <cstdio>
#include <cstring>

namespace Spiral
{
	namespace Panels
	{
		static PanelControlRegistry::Entry s_LCD("LCD", &LCDControl::Create);

		PanelControl *LCDControl::Create(Panel &panel, const Spumoni::JSON &node)
		{
			return Viewed(new LCDControl(panel, node));
		}

		static bool FormatsOneNumber(const std::string &format)
		{
			int numbers = 0;

			for (size_t i = 0; i < format.size(); ++i)
			{
				if (format[i] != '%')
					continue;

				if (i + 1 < format.size() && format[i + 1] == '%')
				{
					++i;
					continue;
				}

				i = format.find_first_not_of("+-. 0123456789", i + 1);

				if (i == std::string::npos || !std::strchr("fgeFGE", format[i]))
					return false;

				++numbers;
			}

			return numbers == 1;
		}

		LCDControl::LCDControl(Panel &panel, const Spumoni::JSON &node):
			PanelControl(panel, node),
			m_Readout(MakeView<ReadoutView>("LCD", *this, node)),
			m_Format(TextOf(node.Get("format"))),
			m_Empty(TextOf(node.Get("placeholder")))
		{
			const Spumoni::JSON *role = node.Get("color_role");
			if (role && (role->GetType() != Spumoni::JSON::String || role->Text() != "entry.text"))
				panel.Report(Name() + ".color_role: expected entry.text");

			const Spumoni::JSON *texts = node.Get("texts");

			if (texts && texts->GetType() == Spumoni::JSON::Array)
			{
				for (size_t i = 0; i < texts->Size(); ++i)
					m_Texts.push_back(TextOf(texts->At(i)));
			}

			if (!m_Format.empty() && !FormatsOneNumber(m_Format))
			{
				panel.Report(Name() + ".format: expected one number, such as %.0f");
				m_Format.clear();
			}

			if (m_Format.empty())
				m_Format = "%1.5f";

			if (m_Readout)
				Adopt(m_Readout);
		}

		void LCDControl::Show(const std::string &text, int cursor)
		{
			if (text == m_Shown)
				return;

			m_Shown = text;
			m_Readout->SetReadout(text, cursor);
		}

		void LCDControl::Load()
		{
			if (!Property())
				return;

			if (Property()->GetKind() != PanelProperty::String)
			{
				SetAttribute("value", Value());

				return;
			}

			const std::string text = Text();
			Show(text.empty() ? m_Empty : text, text.empty() ? 0 : (int)text.size() - 1);
		}

		void LCDControl::SetAttribute(const std::string &attribute, double value)
		{
			if (attribute != "value")
				return;

			if (!m_Texts.empty())
			{
				int index = (int)value;

				if (index < 0)
					index = 0;

				if (index >= (int)m_Texts.size())
					index = (int)m_Texts.size() - 1;

				Show(m_Texts[index], -1);

				return;
			}

			char text[64];
			std::snprintf(text, sizeof(text), m_Format.c_str(), value);
			Show(text, -1);
		}
	}
}
