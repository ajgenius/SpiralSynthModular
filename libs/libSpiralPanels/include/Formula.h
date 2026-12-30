// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_DATA_FORMULA_H
#define SPIRAL_DATA_FORMULA_H

#include <set>
#include <string>
#include <vector>

namespace Spiral
{
	namespace Data
	{
		class Formula
		{
		public:
			class Names
			{
			public:
				virtual ~Names() {}
				virtual bool HasField(const std::string &name) const = 0;
				virtual double Field(const std::string &name) const = 0;
			};

			static bool Parse(const std::string &text, Formula &out, std::string &problem);

			bool Verify(const Names &names, std::string &problem) const;
			double Evaluate(const Names &names) const;
			std::set<std::string> Fields() const;

		private:
			enum Operation
			{
				Constant,
				Field,
				Negate,
				Absolute,
				Sine,
				Triangle,
				Saw,
				Square,
				Add,
				Subtract,
				Multiply,
				Divide
			};

			struct Step
			{
				Operation Do;
				double Number;
				std::string Name;
			};

			class Reader;
			static bool Function(const std::string &name, Operation &out);
			static double Apply(Operation operation, double value);
			std::vector<Step> m_Steps;
		};
	}
}
#endif
