// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SSM_PATTERN_ORDER_H
#define SSM_PATTERN_ORDER_H

#include "Property.h"
#include <locale>
#include <sstream>

struct PatternOrder
{
	enum { Capacity = 16 };
	Spiral::Core::ListProperty Rows;
	Spiral::Core::UnsignedProperty Step;
	Spiral::Core::ToggleProperty Enabled;

	PatternOrder(): Rows(Spiral::Core::Property::WriteOnly | Spiral::Core::Property::Internal),
		Step(Spiral::Core::Property::ReadOnly, 0, 0, Capacity - 1, 1, 1),
		Enabled(Spiral::Core::Property::WriteOnly | Spiral::Core::Property::Internal, false)
	{
		for (unsigned i = 0; i < Capacity; ++i)
			Rows.Adopt(new Spiral::Core::SignedProperty(Spiral::Core::Property::WriteOnly,
				i ? -1 : 0, -1, Capacity - 1, 1, 1));
	}

	int &Row(unsigned i)
	{
		return static_cast<Spiral::Core::SignedProperty *>(Rows.Values[i])->Value.AsSigned;
	}

	bool Set(unsigned row, int pattern)
	{
		if (row >= Capacity || pattern < -1 || pattern >= Capacity)
			return false;

		Row(row) = pattern;
		Enabled.Value.AsBoolean = Row(0) >= 0;
		if (!Enabled.Value.AsBoolean || Row(Step.Value.AsUnsigned) < 0)
			Step.Value.AsUnsigned = 0;
		return true;
	}

	void Select(unsigned pattern)
	{
		Step.Value.AsUnsigned = 0;
		for (unsigned i = 0; i < Capacity && Row(i) >= 0; ++i)
			if (Row(i) == int(pattern))
			{
				Step.Value.AsUnsigned = i;
				break;
			}
	}

	template<class HasLength>
	int Next(HasLength playable)
	{
		unsigned row = Step.Value.AsUnsigned;
		for (unsigned i = 0; i < Capacity; ++i)
		{
			if (++row == Capacity || Row(row) < 0)
				row = 0;
			if (Row(row) >= 0 && playable(unsigned(Row(row))))
			{
				Step.Value.AsUnsigned = row;
				return Row(row);
			}
		}
		return -1;
	}

	bool Restore(Spiral::Core::Description::Reader &in)
	{
		for (unsigned i = 0; i < Capacity; ++i)
			Row(i) = i ? -1 : 0;
		Step.Value.AsUnsigned = 0;
		Enabled.Value.AsBoolean = false;

		if (!in.Named())
			return true;

		if (in.HasShape(Rows.GetKey()))
		{
			int count = 0;
			in.Count(Rows, count);

			if (count != Capacity || !Rows.Restore(in) || !Step.Restore(in) || !Enabled.Restore(in) || in.Failed())
				return false;

			for (unsigned i = 0; i < Capacity; ++i)
				if (Row(i) < -1 || Row(i) >= Capacity)
					return false;
			return Step.Value.AsUnsigned < Capacity && (!Enabled.Value.AsBoolean || Row(0) >= 0);
		}

		return true;
	}
};
#endif
