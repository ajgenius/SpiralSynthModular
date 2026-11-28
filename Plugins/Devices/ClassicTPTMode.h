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
	ClassicTPTMode() : SetProperty(Property::WriteOnly, 0, Choices()) {}

	bool ReadTPT(ChannelHandler &channels, bool active)
	{
		const unsigned requested = Value.AsUnsigned;
		if (requested > 1)
		{
			// Raw channel writes bypass the choices. Keep the current filter history.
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
			Value.AsUnsigned = value.AsUnsigned;
		else if (value.Type == NumericPropertyValue::Signed && value.AsSigned >= 0 && value.AsSigned <= 1)
			Value.AsUnsigned = static_cast<unsigned>(value.AsSigned);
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
			Value.AsUnsigned = static_cast<unsigned>(selection);

		return true;
	}

private:
	static NamedPropertySet Choices()
	{
		const NamedPropertyValue modes[] = {{"Classic", DefaultUnsigned(0)}, {"TPT", DefaultUnsigned(1)}};
		return NamedPropertySet(modes, 2);
	}
};

} // namespace Core
} // namespace Spiral

#endif
