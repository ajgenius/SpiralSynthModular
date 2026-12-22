// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PROPERTY_DESCRIPTION_H
#define SPIRAL_PROPERTY_DESCRIPTION_H
#include <map>
#include <string>
#include <vector>

namespace Spiral { namespace Core {
	class PropertyDescription
	{
	public:
		PropertyDescription() {}
		PropertyDescription(const std::string &name, const std::string &type,
		                    const std::string &className) :
			Name(name), Type(type), PropertyClassName(className) {}

		std::string Name;
		std::string Type;
		std::string PropertyClassName;

		std::map<std::string, std::string> Values;

		std::vector<PropertyDescription> Children;

		std::string Value() const
		{
			std::map<std::string, std::string>::const_iterator i = Values.find("value");
			return i == Values.end() ? std::string() : i->second;
		}

		bool HasValue() const
		{
			return Values.find("value") != Values.end();
		}

		void SetValue(const std::string &text)
		{
			Values["value"] = text;
		}

		void SetValue(const std::string &key, const std::string &text)
		{
			Values[key] = text;
		}

		bool operator==(const PropertyDescription &other) const
		{
			return Name == other.Name && Type == other.Type && PropertyClassName == other.PropertyClassName
				&& Values == other.Values && Children == other.Children;
		}

		PropertyDescription &AddChild()
		{
			Children.push_back(PropertyDescription());
			return Children.back();
		}
	};
}}
#endif
