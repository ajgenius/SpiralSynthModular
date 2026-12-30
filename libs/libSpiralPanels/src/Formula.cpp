// SPDX-License-Identifier: GPL-2.0-or-later
#include "Formula.h"
#include <cmath>
#include <cstdlib>

namespace Spiral
{
	namespace Data
	{
		class Formula::Reader
		{
		public:
			Reader(const std::string &text, std::vector<Step> &steps, std::string &problem):
				m_Text(text),
				m_Steps(steps),
				m_Problem(problem),
				m_At(0),
				m_Depth(0)
			{
			}

			bool Read()
			{
				if (!Sum())
					return false;

				return Peek() == '\0' || Refuse("an operator");
			}

		private:
			static bool Digit(char c)
			{
				return c >= '0' && c <= '9';
			}

			static bool Letter(char c)
			{
				return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
			}

			char At(size_t index) const
			{
				return index < m_Text.size() ? m_Text[index] : '\0';
			}

			char Peek()
			{
				while (At(m_At) == ' ')
					++m_At;

				return At(m_At);
			}

			bool Refuse(const std::string &wanted)
			{
				const std::string rest = m_At < m_Text.size() ? "\"" + m_Text.substr(m_At) + "\"" : "the end";
				m_Problem = "a formula needs " + wanted + " at " + rest;
				return false;
			}

			bool Push(Operation operation, double number = 0, const std::string &name = std::string())
			{
				const Step step = {operation, number, name};
				m_Steps.push_back(step);
				return true;
			}

			bool Sum()
			{
				if (!Product())
					return false;

				while (Peek() == '+' || Peek() == '-')
				{
					const Operation operation = At(m_At++) == '+' ? Add : Subtract;

					if (!Product())
						return false;

					Push(operation);
				}

				return true;
			}

			bool Product()
			{
				if (!Value())
					return false;

				while (Peek() == '*' || Peek() == '/')
				{
					const Operation operation = At(m_At++) == '*' ? Multiply : Divide;

					if (!Value())
						return false;

					Push(operation);
				}

				return true;
			}

			bool Bracketed()
			{
				if (Peek() != '(')
					return Refuse("(");

				++m_At;

				if (!Sum())
					return false;

				if (Peek() != ')')
					return Refuse(")");

				++m_At;
				return true;
			}

			bool Value()
			{
				if (++m_Depth > MostNested)
					return Refuse("fewer brackets");

				const bool read = Term();
				--m_Depth;
				return read;
			}

			bool Term()
			{
				const char next = Peek();
				const size_t from = m_At;

				if (next == '-')
				{
					++m_At;
					return Value() && Push(Negate);
				}

				if (next == '(')
					return Bracketed();

				if (Digit(next))
				{
					while (Digit(At(m_At)))
						++m_At;

					if (At(m_At) == '.' && Digit(At(m_At + 1)))
						for (++m_At; Digit(At(m_At)); ++m_At)
							;

					return Push(Constant, std::atof(m_Text.substr(from, m_At - from).c_str()));
				}

				if (!Letter(next))
					return Refuse("a number, a property or (");

				while (Letter(At(m_At)) || Digit(At(m_At)))
					++m_At;

				const std::string name = m_Text.substr(from, m_At - from);

				if (Peek() != '(')
					return Push(Field, 0, name);

				Operation function;

				if (!Function(name, function))
				{
					m_At = from;
					return Refuse("a known function");
				}

				return Bracketed() && Push(function);
			}

			static const int MostNested = 64;
			const std::string &m_Text;
			std::vector<Step> &m_Steps;
			std::string &m_Problem;
			size_t m_At;
			int m_Depth;
		};

		bool Formula::Function(const std::string &name, Operation &out)
		{
			static const struct
			{
				const char *Name;
				Operation Do;
			} known[] = {
				{"abs", Absolute},
				{"sine", Sine},
				{"triangle", Triangle},
				{"saw", Saw},
				{"square", Square},
			};

			for (size_t i = 0; i < sizeof known / sizeof known[0]; ++i)
			{
				if (name == known[i].Name)
				{
					out = known[i].Do;
					return true;
				}
			}

			return false;
		}

		double Formula::Apply(Operation operation, double value)
		{
			if (operation == Negate)
				return -value;

			if (operation == Absolute)
				return std::fabs(value);

			const double cycle = value - std::floor(value);

			if (operation == Sine)
				return std::sin(cycle * 2 * 3.14159265358979323846);

			if (operation == Triangle)
				return cycle < 0.5 ? 4 * cycle - 1 : 3 - 4 * cycle;

			if (operation == Saw)
				return 2 * cycle - 1;

			return cycle < 0.5 ? 1 : -1;
		}

		bool Formula::Parse(const std::string &text, Formula &out, std::string &problem)
		{
			out = Formula();
			return Reader(text, out.m_Steps, problem).Read();
		}

		bool Formula::Verify(const Names &names, std::string &problem) const
		{
			for (size_t i = 0; i < m_Steps.size(); ++i)
			{
				if (m_Steps[i].Do == Field && !names.HasField(m_Steps[i].Name))
				{
					problem = "unknown property " + m_Steps[i].Name;
					return false;
				}
			}

			return true;
		}

		std::set<std::string> Formula::Fields() const
		{
			std::set<std::string> fields;

			for (size_t i = 0; i < m_Steps.size(); ++i)
				if (m_Steps[i].Do == Field)
					fields.insert(m_Steps[i].Name);

			return fields;
		}

		double Formula::Evaluate(const Names &names) const
		{
			std::vector<double> held;

			for (size_t i = 0; i < m_Steps.size(); ++i)
			{
				const Step &step = m_Steps[i];

				if (step.Do == Constant || step.Do == Field)
				{
					held.push_back(step.Do == Constant ? step.Number : names.Field(step.Name));
					continue;
				}

				const double last = held.back();

				if (step.Do < Add)
				{
					held.back() = Apply(step.Do, last);
					continue;
				}

				held.pop_back();
				double &first = held.back();

				if (step.Do == Add)
					first += last;
				else if (step.Do == Subtract)
					first -= last;
				else if (step.Do == Multiply)
					first *= last;
				else
					first = last == 0 ? 0 : first / last;
			}

			const double value = held.empty() ? 0 : held.back();
			return value - value == 0 ? value : 0;
		}
	}
}
