// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_RETAINED_INDEX_PROPERTY_H
#define SPIRAL_RETAINED_INDEX_PROPERTY_H

#include "Property.h"
#include <sstream>

namespace Spiral {
namespace Core {

// For selectors whose unsigned values are their zero-based choice indices.
class RetainedIndexProperty : public SetProperty
{
public:
	RetainedIndexProperty(unsigned initial, PropertySet choices)
	    : SetProperty(Property::WriteOnly, initial, choices), m_Count(choices.size()),
	      m_LastAccepted(initial), m_Channels(NULL) {}

	virtual void RegisterChannel(ChannelHandler &channels, std::string label)
	{
		channels.RegisterIndexInput(label, &Value.AsUnsigned, m_Count);
		m_Channels = &channels;
	}

	unsigned ReadIndex()
	{
		if (Value.Type == NumericPropertyValue::Unsigned && Value.AsUnsigned < m_Count)
			m_LastAccepted = Value.AsUnsigned;
		else
		{
			if (m_Channels && Value.Type == NumericPropertyValue::Unsigned)
				m_Channels->RejectIntEdit(GetLabel(), static_cast<int>(Value.AsUnsigned), m_LastAccepted);
			Value = DefaultUnsigned(m_LastAccepted);
		}
		return m_LastAccepted;
	}

	virtual void CopyValue(const Property &source)
	{
		const NumericProperty *property = dynamic_cast<const NumericProperty *>(&source);
		if (!property)
			return;

		const NumericPropertyValue &value = property->Value;
		if (value.Type == NumericPropertyValue::Unsigned && value.AsUnsigned < m_Count)
			Store(value.AsUnsigned);
		else if (value.Type == NumericPropertyValue::Signed && value.AsSigned >= 0
		         && static_cast<unsigned>(value.AsSigned) < m_Count)
			Store(static_cast<unsigned>(value.AsSigned));
	}

	virtual bool Restore(Description::Reader &reader)
	{
		std::string token;
		if (reader.Named())
		{
			const int at = reader.Find(GetKey());
			if (at < 0 || !reader.At(at, token))
				return true;
		}
		else if (reader.More())
			reader.Value(token);

		// Integer extraction on its own accepts prefixes such as "1oops".
		std::istringstream text(token);
		int index;
		if ((text >> index) && (text >> std::ws).eof() && index >= 0 && static_cast<unsigned>(index) < m_Count)
			Store(static_cast<unsigned>(index));
		return true;
	}

private:
	unsigned m_Count;
	unsigned m_LastAccepted;
	ChannelHandler *m_Channels;

	void Store(unsigned index)
	{
		m_LastAccepted = index;
		Value = DefaultUnsigned(index);
		if (m_Channels)
			m_Channels->Set(GetLabel(), static_cast<int>(index));
	}
};

} // namespace Core
} // namespace Spiral

#endif
