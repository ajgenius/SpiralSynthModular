// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_CLASSIC_TPT_MODE_H
#define SPIRAL_CLASSIC_TPT_MODE_H

#include "Property.h"
#include <sstream>

namespace Spiral {
namespace Core {

class ClassicTPTMode : public SetProperty
{
public:
	ClassicTPTMode() : SetProperty(Property::WriteOnly, 0, Choices()), m_Channels(NULL) {}

	virtual void RegisterChannel(ChannelHandler &channels, std::string label)
	{
		channels.RegisterIndexInput(label, &Value.AsUnsigned, 2);
		m_Channels = &channels;
	}

	bool ReadTPT(ChannelHandler &channels, bool active)
	{
		const unsigned requested = Value.AsUnsigned;
		if (requested > 1)
		{
			// Recover if the live property itself was overwritten outside the channel.
			channels.RejectIntEdit("Mode", static_cast<int>(requested), active);
			Value.AsUnsigned = active;
		}
		return Value.AsUnsigned == 1;
	}

	virtual void CopyValue(const Property &source)
	{
		// Old patches store an integer. Accept either integer tag and preserve the selector's type.
		const NumericProperty *property = dynamic_cast<const NumericProperty *>(&source);
		if (!property)
			return;

		const NumericPropertyValue &value = property->Value;
		if (value.Type == NumericPropertyValue::Unsigned && value.AsUnsigned <= 1)
			Store(value.AsUnsigned);
		else if (value.Type == NumericPropertyValue::Signed && value.AsSigned >= 0 && value.AsSigned <= 1)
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

		// Formatted integer extraction alone accepts the prefix of "1.5" or "0oops".
		std::istringstream text(token);
		int selection;
		if ((text >> selection) && (text >> std::ws).eof() && (selection == 0 || selection == 1))
			Store(static_cast<unsigned>(selection));

		return true;
	}

private:
	ChannelHandler *m_Channels;

	void Store(unsigned selection)
	{
		// The next channel update must also see edits from a property copy or patch restore.
		if (m_Channels)
			m_Channels->Set(GetLabel(), static_cast<int>(selection));
		Value.AsUnsigned = selection;
	}

	static NamedPropertySet Choices()
	{
		const NamedPropertyValue modes[] = {{"Classic", DefaultUnsigned(0)}, {"TPT", DefaultUnsigned(1)}};
		return NamedPropertySet(modes, 2);
	}
};

} // namespace Core
} // namespace Spiral

#endif
