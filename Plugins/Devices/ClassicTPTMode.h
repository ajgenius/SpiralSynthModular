// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_CLASSIC_TPT_MODE_H
#define SPIRAL_CLASSIC_TPT_MODE_H

#include "RetainedIndexProperty.h"

namespace Spiral {
namespace Core {

class ClassicTPTMode : public RetainedIndexProperty
{
public:
	ClassicTPTMode() : RetainedIndexProperty(0, Choices()) {}

	bool ReadTPT() { return ReadIndex() == 1; }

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
