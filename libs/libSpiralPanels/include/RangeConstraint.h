// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_DATA_RANGE_CONSTRAINT_H
#define SPIRAL_DATA_RANGE_CONSTRAINT_H

#include "Handlers.h"
#include <string>

namespace Spumoni
{
	class JSON;
}

namespace Spiral
{
	namespace Data
	{
		class RangeConstraint
		{
		public:
			enum Part
			{
				Minimum,
				Value,
				Maximum,
				Parts
			};

			RangeConstraint(): m_Clamp(false) {}

			static bool Parse(const Spumoni::JSON &node, const Handlers::Scope &scope, RangeConstraint &out,
					  std::string &problem);

			bool Has(Part part) const
			{
				return !m_Property[part].empty();
			}

			const std::string &Property(Part part) const
			{
				return m_Property[part];
			}

			const Handlers::Actions &Writes(Part part) const
			{
				return m_Writes[part];
			}

			bool Names(const std::string &property, Part &part) const;
			bool Clamp() const { return m_Clamp; }

			void Apply(Part part, double value, double values[Parts], bool &swapped) const;

		private:
			std::string m_Property[Parts];
			Handlers::Actions m_Writes[Parts];
			bool m_Clamp;
		};
	}
}
#endif
