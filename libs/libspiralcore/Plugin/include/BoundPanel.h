// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SSM_BOUND_PANEL_H
#define SSM_BOUND_PANEL_H
#include <map>
#include <string>
#include <vector>

namespace Spiral
{
	struct ControlTarget
	{
		std::string Device, Property, Control;
		long Order;
		ControlTarget(): Order(-1) {}
		ControlTarget(const std::string &device, const std::string &property)
			: Device(device), Property(property), Order(-1)
		{
		}
	};

	struct BoundRadio
	{
		double Choice;
		std::string Glyph, Text;
		BoundRadio(): Choice(0) {}
	};

	class BoundPanel
	{
	public:
		typedef std::map<std::string, ControlTarget> Targets;
		Targets Bindings;
		std::string Layout;
		bool Add(const std::string &device, const std::string &property, const std::string &widget,
		         const std::string &label, const std::vector<double> &choices = std::vector<double>());
		bool AddControl(const std::string &device, const std::string &property, const std::string &control,
		                const std::string &widget, const std::string &label,
		                const std::vector<double> &choices, const BoundRadio *radio);
		bool Contains(const std::string &device, const std::string &property, const std::string &control) const;
		std::vector<std::string> Rows() const;
		bool Move(const std::string &alias, size_t to);
		bool Remove(const std::string &alias);
		void RemoveDevice(const std::string &id);
		void RenameDevice(const std::string &from, const std::string &to);
	};
}
#endif
