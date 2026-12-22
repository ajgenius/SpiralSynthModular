// SPDX-License-Identifier: GPL-2.0-or-later
#include "RangeConstraint.h"
#include "JSON.h"

namespace Spiral
{
	namespace Data
	{
		namespace
		{
			const char *const PartNames[RangeConstraint::Parts] = {"minimum", "value", "maximum"};

			bool Refuse(std::string &problem, const std::string &why)
			{
				problem = why;
				return false;
			}
		}

		bool RangeConstraint::Parse(const Spumoni::JSON &node, const Handlers::Scope &scope, RangeConstraint &out,
					    std::string &problem)
		{
			if (node.GetType() != Spumoni::JSON::Object)
				return Refuse(problem, "a range is an object");

			const std::vector<std::string> keys = node.Keys();
			for (size_t k = 0; k < keys.size(); ++k)
				if (keys[k] != PartNames[Minimum] && keys[k] != PartNames[Value] && keys[k] != PartNames[Maximum] &&
				    keys[k] != "clamp")
					return Refuse(problem, "unknown key " + keys[k] + " in a range");

			out = RangeConstraint();
			for (int p = 0; p < Parts; ++p)
			{
				const std::string part = PartNames[p];
				const Spumoni::JSON *member = node.Get(part);

				if (!member)
				{
					if (p != Value)
						return Refuse(problem, "a range names its " + part);

					continue;
				}

				const Spumoni::JSON *property =
					member->GetType() == Spumoni::JSON::Object ? member->Get("property") : NULL;
				if (!property || property->GetType() != Spumoni::JSON::String || property->Text().empty())
					return Refuse(problem, "a range's " + part + " names a property");

				const std::vector<std::string> named = member->Keys();
				for (size_t k = 0; k < named.size(); ++k)
					if (named[k] != "property" && named[k] != "write")
						return Refuse(problem, "unknown key " + named[k] + " in a range's " + part);

				if (!scope.HasField(property->Text()))
					return Refuse(problem, "unknown property " + property->Text());

				Part other;
				if (out.Names(property->Text(), other))
					return Refuse(problem, "a range names " + property->Text() + " twice");

				out.m_Property[p] = property->Text();
				if (!Handlers::ParseWrites(member->Get("write"), scope, "value_changed", out.m_Writes[p], problem))
					return false;
			}

			if (const Spumoni::JSON *clamp = node.Get("clamp"))
			{
				if (clamp->GetType() != Spumoni::JSON::Boolean)
					return Refuse(problem, "a range's clamp is true or false");

				out.m_Clamp = clamp->AsBool();
			}
			return true;
		}

		bool RangeConstraint::Names(const std::string &property, Part &part) const
		{
			for (int p = 0; p < Parts; ++p)
				if (!m_Property[p].empty() && m_Property[p] == property)
				{
					part = (Part)p;
					return true;
				}
			return false;
		}

		void RangeConstraint::Apply(Part part, double value, double values[Parts], bool &swapped) const
		{
			swapped = false;
			if (part == Value)
			{
				if (m_Clamp)
					value = value < values[Minimum]   ? values[Minimum]
							: value > values[Maximum] ? values[Maximum]
													  : value;
				else if (value < values[Minimum])
					values[Minimum] = value;
				else if (value > values[Maximum])
					values[Maximum] = value;
				values[Value] = value;
				return;
			}

			values[part] = value;
			if (values[Minimum] > values[Maximum])
			{
				const double low = values[Maximum];
				values[Maximum] = values[Minimum];
				values[Minimum] = low;
				swapped = true;
			}

			if (!Has(Value))
				return;

			if (part == Minimum && values[Value] < values[Minimum])
				values[Value] = values[Minimum];
			if (part == Maximum && values[Value] > values[Maximum])
				values[Value] = values[Maximum];
		}
	}
}
