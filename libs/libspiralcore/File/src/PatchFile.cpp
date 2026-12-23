// SPDX-License-Identifier: GPL-2.0-or-later
/*  SpiralSynthModular
 *  Copyright (C) 2026 ajgenius
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
#include "PatchFile.h"
#include "NoteSnapMask.h"
#include "EventMapImport.h"
#include "PatchProject.h"
#include "FileVersion.h"
#include "JSON.h"
#include "Compatibility.h"

#include <cerrno>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <vector>

namespace Spiral
{
	namespace File
	{
		using Core::PropertyDescription;
		using Core::DeviceDescription;
		using Core::SubPatchConfig;
		using Core::WireDescription;
		using Core::ObjectDescription;
		using Core::StateValue;
		using Core::PortBind;
		using Core::PortName;
		using Core::PatchDescription;
		using Core::MidiDeviceDescription;
		using Core::MidiBindingDescription;
		using Core::Description;

		namespace
		{
			typedef Spumoni::JSON J;

			std::string ScalarText(const J *v)
			{
				if (!v)
					return std::string();

				switch (v->GetType())
				{
				case J::String:
				case J::Number:
					return v->Text();
				case J::Boolean:
					return v->AsBool() ? "true" : "false";
				default:
					return std::string();
				}
			}

			bool IsScalar(const J *v)
			{
				return v && v->GetType() != J::Object && v->GetType() != J::Array;
			}

			bool LooksNumeric(const std::string &text)
			{
				if (text.empty())
					return false;
				char *end = NULL;
				errno = 0;
				const double value = std::strtod(text.c_str(), &end);

				return errno == 0 && end && *end == 0 && text[0] != ' ' && SSMCompat::IsFinite(value);
			}

			long LongOr(const J *v, long fallback)
			{
				long value = 0;
				if (v && v->Integer(value))
					return value;

				const std::string text = ScalarText(v);
				char *end = NULL;
				value = std::strtol(text.c_str(), &end, 10);
				return (!text.empty() && end && *end == 0) ? value : fallback;
			}

			std::string Decimal(long n)
			{
				char text[32];
				std::snprintf(text, sizeof(text), "%ld", n);
				return text;
			}

			J *MakeScalar(const std::string &text, bool asString)
			{
				if (!asString)
				{
					if (text == "true" || text == "false")
						return J::MakeBoolean(text == "true");

					if (LooksNumeric(text))
						return J::MakeNumber(text);
				}

				return J::MakeString(text);
			}

			struct ItemShape
			{
				std::string Name;
				std::string Type;
				std::string Class;
				std::vector<std::string> Columns;
				std::map<std::string, size_t> Uses;

				bool Scalar() const
				{
					return Columns.size() == 1 && Columns[0] == "value";
				}
			};

			typedef std::vector<ItemShape> ArrayShape;
			typedef std::map<std::string, std::string> Fields;

			bool CollectItems(const PropertyDescription &list, ArrayShape &shape, size_t depth,
				size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
				{
					const PropertyDescription &child = list.Children[i];
					if (child.Type.empty())
						return false;

					if (depth == shape.size())
					{
						shape.push_back(ItemShape());
						shape.back().Name = child.Name;
						shape.back().Type = child.Type;
						shape.back().Class = child.PropertyClassName;
					}

					ItemShape &item = shape[depth];
					if (item.Type != child.Type || item.Class != child.PropertyClassName || item.Name != child.Name)
						return false;

					if (child.Type == "complex")
					{
						if (!child.Values.empty() || !CollectItems(child, shape, depth + 1, 0, child.Children.size()))
							return false;
						continue;
					}

					if (child.Children.size())
						return false;

					for (Fields::const_iterator field = child.Values.begin(); field != child.Values.end();
						++field)
					{
						++item.Uses[field->first];
						if (field->first.empty() || item.Uses.size() > 64)
							return false;
					}
				}

				return true;
			}

			J *ItemJSON(const ArrayShape &shape, size_t depth)
			{
				const ItemShape &item = shape[depth];
				J *node = J::MakeObject();
				node->SetOwned("type", J::MakeString(item.Type));
				if (!item.Class.empty())
					node->SetOwned("class", J::MakeString(item.Class));
				if (!item.Name.empty())
					node->SetOwned("name", J::MakeString(item.Name));

				if (depth + 1 < shape.size())
					node->SetOwned("item", ItemJSON(shape, depth + 1));
				else if (item.Type != "complex" && !item.Scalar())
				{
					J *columns = J::MakeArray();
					for (size_t i = 0; i < item.Columns.size(); ++i)
						columns->AppendOwned(J::MakeString(item.Columns[i]));
					node->SetOwned("columns", columns);
				}

				return node;
			}

			J *RowsJSON(const PropertyDescription &list, const ArrayShape &shape, size_t depth,
				size_t begin, size_t end)
			{
				J *rows = J::MakeArray();
				for (size_t i = begin; i < end; ++i)
				{
					const PropertyDescription &child = list.Children[i];
					const ItemShape &item = shape[depth];
					if (item.Type == "complex")
					{
						rows->AppendOwned(RowsJSON(child, shape, depth + 1, 0, child.Children.size()));
						continue;
					}

					if (item.Scalar())
					{
						const Fields::const_iterator value = child.Values.find("value");
						rows->AppendOwned(value == child.Values.end() ? J::MakeNull()
							: MakeScalar(value->second, child.Type == "string"));
						continue;
					}

					J *row = J::MakeArray();
					for (size_t c = 0; c < item.Columns.size(); ++c)
					{
						const std::string &key = item.Columns[c];
						const Fields::const_iterator field = child.Values.find(key);
						if (field == child.Values.end())
							continue;

						while (row->Size() < c)
							row->AppendOwned(J::MakeNull());
						row->AppendOwned(MakeScalar(field->second, child.Type == "string" && key == "value"));
					}

					rows->AppendOwned(row);
				}

				return rows;
			}

			bool WriteArray(const PropertyDescription &list, J &node, size_t begin, size_t end, bool run)
			{
				if (list.Type != "complex" || begin == end || list.Values.count("item"))
					return false;

				ArrayShape shape;
				if (!CollectItems(list, shape, 0, begin, end))
					return false;

				ItemShape &leaf = shape.back();
				typedef std::pair<size_t, std::string> Column;
				std::vector<Column> order;

				for (std::map<std::string, size_t>::const_iterator i = leaf.Uses.begin(); i != leaf.Uses.end();
					++i)
				{
					if (i->first == "value")
						leaf.Columns.push_back(i->first);
					else
						order.push_back(Column(i->second, i->first));
				}

				std::sort(order.begin(), order.end());
				for (size_t c = order.size(); c > 0; --c)
					leaf.Columns.push_back(order[c - 1].second);

				J *target = run ? J::MakeObject() : &node;
				if (run)
					node.AppendOwned(target);
				target->SetOwned("item", ItemJSON(shape, 0));
				target->SetOwned(run ? "rows" : "values", RowsJSON(list, shape, 0, begin, end));

				return true;
			}

			bool ReadItems(const J *node, ArrayShape &shape)
			{
				while (node)
				{
					if (node->GetType() != J::Object)
						return false;

					const J *type = node->Get("type");
					const J *name = node->Get("name");
					const J *cls = node->Get("class");
					const J *columns = node->Get("columns");

					if (!type || type->GetType() != J::String || type->Text().empty()
						|| (name && name->GetType() != J::String) || (cls && cls->GetType() != J::String))
						return false;

					shape.push_back(ItemShape());
					ItemShape &item = shape.back();
					item.Name = ScalarText(name);
					item.Type = type->Text();
					item.Class = ScalarText(cls);
					node = node->Get("item");
					if (item.Type == "complex" && !columns)
						continue;

					if (item.Type == "complex" || node)
						return false;

					if (!columns)
						item.Columns.push_back("value");
					else
					{
						if (columns->GetType() != J::Array)
							return false;

						std::set<std::string> seen;
						for (size_t c = 0; c < columns->Size(); ++c)
						{
							const J *key = columns->At(c);
							if (!key || key->GetType() != J::String || key->Text().empty()
								|| !seen.insert(key->Text()).second)
								return false;

							item.Columns.push_back(key->Text());
						}
					}
				}

				return true;
			}

			bool ReadRows(const J *rows, const ArrayShape &shape, size_t depth, PropertyDescription &list)
			{
				if (!rows || rows->GetType() != J::Array)
					return false;

				if (depth == shape.size())
					return rows->Size() == 0;

				const ItemShape &item = shape[depth];
				for (size_t i = 0; i < rows->Size(); ++i)
				{
					const J *row = rows->At(i);
					PropertyDescription &child = list.AddChild();
					child.Name = item.Name;
					child.Type = item.Type;
					child.PropertyClassName = item.Class;
					if (item.Type == "complex")
					{
						if (!ReadRows(row, shape, depth + 1, child))
							return false;
						continue;
					}

					if (!item.Scalar() && (row->GetType() != J::Array || row->Size() > item.Columns.size()))
						return false;

					const size_t count = item.Scalar() ? 1 : row->Size();
					for (size_t c = 0; c < count; ++c)
					{
						const J *value = item.Scalar() ? row : row->At(c);
						if (!IsScalar(value))
							return false;

						if (value->GetType() != J::Null)
							child.SetValue(item.Columns[c], ScalarText(value));
					}
				}

				return true;
			}

			bool ReadProperty(const J &node, PropertyDescription &out)
			{
				out.Name = ScalarText(node.Get("name"));
				out.Type = ScalarText(node.Get("type"));
				out.PropertyClassName = ScalarText(node.Get("class"));
				std::vector<std::string> keys = node.Keys();

				for (size_t i = 0; i < keys.size(); ++i)
				{
					const std::string &key = keys[i];
					if (key == "name" || key == "type" || key == "class" || key == "values")
						continue;

					const J *v = node.Get(key);
					if (IsScalar(v) && v->GetType() != J::Null)
						out.SetValue(key, ScalarText(v));
				}

				const J *children = node.Get("values");
				const J *item = node.Get("item");

				if (item && item->GetType() == J::Object)
				{
					ArrayShape shape;
					return out.Type == "complex" && ReadItems(item, shape) && ReadRows(children, shape, 0, out);
				}

				if (!children)
					return true;

				if (children->GetType() != J::Array)
					return false;

				for (size_t i = 0; i < children->Size(); ++i)
				{
					const J *child = children->At(i);
					if (!child || child->GetType() != J::Object)
						return false;

					const J *rows = child->Get("rows");
					if (rows && rows->GetType() == J::Array)
					{
						ArrayShape shape;
						const J *header = child->Get("item");
						if (out.Type != "complex" || !header || child->Keys().size() != 2
							|| !ReadItems(header, shape) || !ReadRows(rows, shape, 0, out))
							return false;
					}
					else if (!ReadProperty(*child, out.AddChild()))
						return false;
				}

				return true;
			}

			void ReadPlacement(const J *gui, ObjectDescription &object)
			{
				if (!gui || gui->GetType() != J::Object)
					return;

				std::vector<std::string> keys = gui->Keys();
				for (size_t i = 0; i < keys.size(); ++i)
				{
					const J *v = gui->Get(keys[i]);
					if (IsScalar(v) && v->GetType() != J::Null)
						object.Values[keys[i]] = ScalarText(v);
				}

				const J *state = gui->Get("state");
				if (!state || state->GetType() != J::Object)
					return;

				keys = state->Keys();
				for (size_t i = 0; i < keys.size(); ++i)
				{
					const J *v = state->Get(keys[i]);
					if (v->GetType() == J::Number)
						object.State[keys[i]] = StateValue(StateValue::Number, v->Text());
					else if (v->GetType() == J::Boolean)
						object.State[keys[i]] = StateValue(StateValue::Boolean, ScalarText(v));
					else if (v->GetType() == J::String)
						object.State[keys[i]] = StateValue(StateValue::String, v->Text());
				}
			}

			bool ReadBodyInto(const J &body, PatchDescription &out, std::string &error);

			void ReadPorts(const J *list, std::vector<PortName> &out)
			{
				if (!list || list->GetType() != J::Array)
					return;
				for (size_t i = 0; i < list->Size(); ++i)
				{
					const J *port = list->At(i);
					if (port && port->GetType() == J::Object)
						out.push_back(PortName(ScalarText(port->Get("name")), ScalarText(port->Get("type"))));
					else
						out.push_back(PortName());
				}
			}

			bool ResolveSlot(const DeviceDescription *device, bool input, const std::string &name, long &index)
			{
				if (!device)
					return false;

				const std::vector<PortName> &ports = input ? device->Inputs : device->Outputs;
				if (!name.empty())
				{
					if (index >= 0 && size_t(index) < ports.size() && ports[index].Name == name)
						return true;

					long found = -1;
					for (size_t i = 0; i < ports.size(); ++i)
					{
						if (ports[i].Name != name)
							continue;

						if (found >= 0)
							return false;

						found = long(i);
					}

					if (found >= 0)
						index = found;
				}

				return index >= 0 && index < 65536;
			}

			bool PortNumber(const std::string &path, bool input, long &index)
			{
				const std::string prefix = input ? "Input/" : "Output/";
				if (path.compare(0, prefix.size(), prefix) != 0 || path.size() == prefix.size())
					return false;

				char *end = NULL;
				index = std::strtol(path.c_str() + prefix.size(), &end, 10);
				return !*end && index >= 0 && index < 65536;
			}

			const DeviceDescription *BindTarget(const DeviceDescription &box, const std::string &path,
				bool input, long &port)
			{
				const PatchDescription *patch = box.Inner();
				size_t at = 0;
				while (patch)
				{
					const size_t first = path.find('/', at);
					if (first == std::string::npos)
						break;

					const size_t second = path.find('/', first + 1);
					if (second == std::string::npos)
						break;

					const DeviceDescription *child = patch->FindDevice(path.substr(first + 1, second - first - 1));
					if (!child || path.substr(at, first - at) != (child->IsSubPatch() ? "SubPatch" : "Device"))
						break;

					at = second + 1;
					if (path.compare(at, 8, "Patch/0/") == 0)
					{
						patch = child->Inner();
						at += 8;
						continue;
					}

					if (PortNumber(path.substr(at), input, port))
						return child;

					break;
				}
				return NULL;
			}

			bool ReadBind(const J &bind, DeviceDescription &device, std::string &error)
			{
				const std::string outer = ScalarText(bind.Get("outer"));
				const bool input = outer.compare(0, 6, "Input/") == 0;
				std::string inner = ScalarText(bind.Get("inner"));
				long slot = -1;
				long port = -1;
				const DeviceDescription *child = BindTarget(device, inner, input, port);

				if (!PortNumber(outer, input, slot)
					|| !ResolveSlot(&device, input, ScalarText(bind.Get("outer_name")), slot)
					|| !ResolveSlot(child, input, ScalarText(bind.Get("inner_name")), port))
				{
					error = "Unresolved or ambiguous SubPatch binding '" + outer + "' to '" + inner + "'";
					return false;
				}

				inner = inner.substr(0, inner.rfind('/') + 1) + Decimal(port);
				device.Binds.push_back(PortBind(input, (unsigned)slot, inner));
				return true;
			}

			void WriteBind(J &node, const DeviceDescription &device, const PortBind &bind)
			{
				const bool input = bind.OuterIsInput;
				node.SetOwned("outer",
					J::MakeString(std::string(input ? "Input/" : "Output/") + Decimal(bind.OuterIndex)));
				node.SetOwned("inner", J::MakeString(bind.InnerPath));

				const std::vector<PortName> &outer = input ? device.Inputs : device.Outputs;
				if (bind.OuterIndex < outer.size() && !outer[bind.OuterIndex].Name.empty())
					node.SetOwned("outer_name", J::MakeString(outer[bind.OuterIndex].Name));

				long port = -1;
				const DeviceDescription *child = BindTarget(device, bind.InnerPath, input, port);
				if (!child)
					return;

				const std::vector<PortName> &inner = input ? child->Inputs : child->Outputs;
				if (size_t(port) < inner.size() && !inner[port].Name.empty())
					node.SetOwned("inner_name", J::MakeString(inner[port].Name));
			}

			bool ReadPanel(const J &sub, BoundPanel &panel, std::string &error)
			{
				const J *layout = sub.Get("panel"), *targets = sub.Get("ControlBinds");
				if ((layout && layout->GetType() != J::Object) || (targets && targets->GetType() != J::Object))
				{
					error = "Invalid SubPatch panel or ControlBinds";
					return false;
				}

				if (layout)
					panel.Layout = layout->Stringify(false);
				if (!targets)
					return true;

				const std::vector<std::string> keys = targets->Keys();
				for (size_t i = 0; i < keys.size(); ++i)
				{
					const J *target = targets->Get(keys[i]);
					const J *id = target->Get("device"), *key = target->Get("property");

					if (keys[i].empty() || !id || id->GetType() != J::String || id->Text().empty() ||
					    !key || key->GetType() != J::String || key->Text().empty())
					{
						error = "Invalid SubPatch control target: " + keys[i];
						return false;
					}

					ControlTarget binding(id->Text(), key->Text());
					const J *control = target->Get("control"), *order = target->Get("order");

					if (control && control->GetType() == J::String)
						binding.Control = control->Text();
					if (order)
						order->Integer(binding.Order);
					panel.Bindings[keys[i]] = binding;
				}

				return true;
			}

			void WritePanel(J &sub, const BoundPanel &panel)
			{
				if (!panel.Layout.empty())
					sub.SetOwned("panel", Spumoni::ParseJSONText(panel.Layout));
				if (panel.Bindings.empty())
					return;

				J *targets = J::MakeObject();
				for (BoundPanel::Targets::const_iterator it = panel.Bindings.begin();
					it != panel.Bindings.end(); ++it)
				{
					J *target = J::MakeObject();
					target->SetOwned("device", J::MakeString(it->second.Device));
					target->SetOwned("property", J::MakeString(it->second.Property));

					if (!it->second.Control.empty())
						target->SetOwned("control", J::MakeString(it->second.Control));
					if (it->second.Order >= 0)
						target->SetOwned("order", J::MakeNumber(Decimal(it->second.Order)));
					targets->SetOwned(it->first, target);
				}

				sub.SetOwned("ControlBinds", targets);
			}

			bool ReadSubPatch(const J *sub, DeviceDescription &device, std::string &error)
			{
				PatchDescription &inner = device.MakeSubPatch();
				device.Config.Voices = 0;

				if (!sub || sub->GetType() != J::Object)
					return true;

				const J *voices = sub->Get("Voices");
				const J *poly = sub->Get("PolyOutput");
				long count = 0;

				if ((voices && (!voices->Integer(count) || count < 0 || count > 256))
				    || (poly && poly->GetType() != J::Boolean))
				{
					error = "Invalid subpatch voice configuration";
					return false;
				}

				device.Config.Mode = SubPatchConfig::ModeSpelling(ScalarText(sub->Get("Mode")));
				device.Config.Voices = count;
				device.Config.PolyOutput = poly && poly->AsBool();
				device.Config.Link = SubPatchConfig::LinkSpelling(ScalarText(sub->Get("Link")));
				device.Config.BufferFrames = LongOr(sub->Get("BufferFrames"), 0);
				device.Config.LinkName = ScalarText(sub->Get("LinkName"));
				const J *body = sub->Get("Patch");

				if (body && body->GetType() == J::Object && !ReadBodyInto(*body, inner, error))
					return false;

				if (!ReadPanel(*sub, inner.Panel, error))
					return false;

				const J *binds = sub->Get("Binds");
				for (size_t b = 0; binds && binds->GetType() == J::Array && b < binds->Size(); ++b)
				{
					const J *bind = binds->At(b);
					if (!bind || bind->GetType() != J::Object)
						continue;

					if (!ReadBind(*bind, device, error))
						return false;
				}

				return true;
			}

			bool ReadDevice(const J &node, const J *gui, PatchDescription &out, std::string &error)
			{
				std::string id = ScalarText(node.Get("patch_id"));
				if (id.empty())
					id = ScalarText(node.Get("id"));
				if (!id.empty() && out.FindDevice(id))
				{
					error = "Duplicate device id '" + id + "' in patch file";
					return false;
				}

				std::string name = ScalarText(node.Get("name"));
				const J *sub = node.Get("SubPatch");
				const bool isSubPatch = (sub && sub->GetType() == J::Object) || name == "SubPatch";

				if (name.empty())
					name = isSubPatch ? "SubPatch" : "Device";

				const J *kind = node.Get("id");
				const bool directKey = !isSubPatch && kind && kind->GetType() == J::String
					&& !kind->Text().empty() && LongOr(kind, -1) == -1 && kind->Text() != "-1";

				ObjectDescription &object = out.AddObject();
				DeviceDescription &device = object.AddDevice();
				device.SetValue("patch_id", id);
				device.SetValue("id", directKey ? "4096" : Decimal(LongOr(kind, -1)));
				if (directKey)
					device.SetValue("key", kind->Text());
				device.SetValue("name", name);
				if (node.Get("version"))
					device.SetValue("version", Decimal(LongOr(node.Get("version"), 0)));
				ReadPorts(node.Get("inputs"), device.Inputs);
				ReadPorts(node.Get("outputs"), device.Outputs);
				if (isSubPatch && !ReadSubPatch(sub, device, error))
					return false;

				const J *props = node.Get("properties");
				if (props && props->GetType() == J::Array)
				{
					const bool legacyLogic = device.Value("id") == "52" &&
						(!device.HasValue("version") || device.Value("version") == "2");
					for (size_t i = 0; i < props->Size(); ++i)
					{
						const J *p = props->At(i);
						if (!p || p->GetType() != J::Object)
							continue;

						PropertyDescription &property = device.AddProperty("", "", "");
						if (!ReadProperty(*p, property))
						{
							error = "Invalid array layout or row in property '" + property.Name + "'";
							return false;
						}

						if ((property.Name == "VERSION" || property.Name == "Version")
						    && property.PropertyClassName == "UnsignedProperty")
						{
							const std::string revision = property.Value();
							const bool snap = device.Value("id") == "24" &&
								(!device.HasValue("version") || device.Value("version") == "0"
												  || device.Value("version") == revision);
							if ((legacyLogic && revision == "2") || snap)
							{
								device.SetValue("version", revision);
								device.Properties.pop_back();
							}
						}
					}
				}

				ReadPlacement(gui, object);
				if (!object.Values.count("text"))
					object.SetValue("text", name);
				return true;
			}

			bool ReadMidi(const J *midi, PatchDescription &out, std::string &error)
			{
				if (!midi)
					return true;

				const J *devices = midi->GetType() == J::Object ? midi->Get("devices") : NULL;
				if (!devices || devices->GetType() != J::Array)
				{
					error = "JSON patch midi must be an object with a devices array";
					return false;
				}

				for (size_t d = 0; d < devices->Size(); ++d)
				{
					const J *device = devices->At(d);
					const J *id = device && device->GetType() == J::Object ? device->Get("device") : NULL;

					if (!IsScalar(id) || id->GetType() == J::Null)
						continue;

					MidiDeviceDescription listed(ScalarText(id));
					const J *bindings = device->Get("bindings");

					for (size_t b = 0; bindings && bindings->GetType() == J::Array && b < bindings->Size();
						++b)
					{
						const J *binding = bindings->At(b);
						if (!binding || binding->GetType() != J::Object)
							continue;

						const J *control = binding->Get("control");
						const J *channel = binding->Get("channel");
						const J *controller = binding->Get("controller");

						if (!control || control->GetType() != J::String || !controller
							|| controller->GetType() != J::Number)
							continue;

						const long number = std::strtol(controller->Text().c_str(), NULL, 10);
						const long on = channel && channel->GetType() == J::Number
											? std::strtol(channel->Text().c_str(), NULL, 10)
											: 0;

						if (number < 0 || number > 127 || on < 0 || on > 16)
							continue;

						listed.Bindings.push_back(MidiBindingDescription(control->Text(), on, number));
					}

					out.Midi.push_back(listed);
				}

				return true;
			}

			J *MidiJSON(const std::vector<MidiDeviceDescription> &midi)
			{
				J *devices = J::MakeArray();
				for (size_t d = 0; d < midi.size(); ++d)
				{
					J *device = J::MakeObject();
					device->SetOwned("device", J::MakeString(midi[d].Device));
					J *bindings = J::MakeArray();

					for (size_t b = 0; b < midi[d].Bindings.size(); ++b)
					{
						const MidiBindingDescription &bound = midi[d].Bindings[b];
						J *binding = J::MakeObject();
						binding->SetOwned("control", J::MakeString(bound.Control));

						if (bound.Channel)
							binding->SetOwned("channel", J::MakeNumber(Decimal(bound.Channel)));
						binding->SetOwned("controller", J::MakeNumber(Decimal(bound.Controller)));
						bindings->AppendOwned(binding);
					}

					device->SetOwned("bindings", bindings);
					devices->AppendOwned(device);
				}

				J *node = J::MakeObject();
				node->SetOwned("devices", devices);
				return node;
			}

			bool ReadBodyInto(const J &body, PatchDescription &out, std::string &error)
			{
				const J *voices = body.Get("Voices");
				long count = 0;
				if (voices && (!voices->Integer(count) || count < 0 || count > 256))
				{
					error = "Invalid patch voice count";
					return false;
				}

				out.Voices = unsigned(count);

				const J *objects = body.Get("objects");
				if (!objects || objects->GetType() != J::Array)
				{
					error = "JSON patch is missing an objects array";
					return false;
				}

				const J *wires = body.Get("wires");
				if (wires && wires->GetType() != J::Array)
				{
					error = "JSON patch wires must be an array";
					return false;
				}

				out.Document = Project::ReadDocument(body);
				const J *keys = body.Get("device_keys");

				if (keys && keys->GetType() != J::Object)
				{
					error = "JSON patch device_keys must be an object";
					return false;
				}

				const J *host = body.Get("host");
				if (host && host->GetType() != J::Object)
				{
					error = "JSON patch host must be an object";
					return false;
				}

				if (host)
				{
					std::vector<std::string> names = host->Keys();
					for (size_t i = 0; i < names.size(); ++i)
					{
						const J *v = host->Get(names[i]);
						if (IsScalar(v) && v->GetType() != J::Null)
							out.Values[names[i]] = ScalarText(v);
					}
				}

				if (!ReadMidi(body.Get("midi"), out, error))
					return false;

				for (size_t oi = 0; oi < objects->Size(); ++oi)
				{
					const J *object = objects->At(oi);
					if (!object || object->GetType() != J::Object)
						continue;

					const J *gui = object->Get("gui");
					const J *devices = object->Get("devices");

					if (!devices || devices->GetType() != J::Array || devices->Size() == 0)
					{
						ObjectDescription &comment = out.AddObject();
						ReadPlacement(gui, comment);
						comment.Values["type"] = "comment";
						continue;
					}

					for (size_t di = 0; di < devices->Size(); ++di)
					{
						const J *device = devices->At(di);
						if (!device || device->GetType() != J::Object)
							continue;

						if (!ReadDevice(*device, gui, out, error))
							return false;

						DeviceDescription &added = out.Objects.back().Devices.back();
						const J *key = keys ? keys->Get(added.Value("id")) : NULL;

						if (LongOr(device->Get("id"), -1) >= 4096 && key && key->GetType() == J::String)
							added.SetValue("key", key->Text());
					}
				}

				for (size_t wi = 0; wires && wi < wires->Size(); ++wi)
				{
					const J *wire = wires->At(wi);
					if (!wire || wire->GetType() != J::Object)
						continue;

					const std::string from = ScalarText(wire->Get("from"));
					const std::string to = ScalarText(wire->Get("to"));
					long output = LongOr(wire->Get("output"), -1);
					long input = LongOr(wire->Get("input"), -1);
					const std::string outputName = ScalarText(wire->Get("output_name"));
					std::string inputName = ScalarText(wire->Get("input_name"));

					if ((wire->Get("output") && output < 0) || (wire->Get("input") && input < 0)
						|| !ResolveSlot(out.FindDevice(from), false, outputName, output)
						|| !ResolveSlot(out.FindDevice(to), true, inputName, input))
					{
						error = "Unresolved or ambiguous wire from '" + from + "' to '" + to + "'";
						return false;
					}

					WireDescription &added = out.AddWire();
					added.FromDevice = from;
					added.FromPort = Decimal(output);
					added.FromPortName = outputName;
					added.ToPortName = inputName;
					added.ToDevice = to;
					added.ToPort = Decimal(input);
				}

				for (size_t o = 0; o < out.Objects.size(); ++o)
					for (size_t d = 0; d < out.Objects[o].Devices.size(); ++d)
					{
						DeviceDescription &device = out.Objects[o].Devices[d];
						if (device.Value("id") != "7" || device.Inputs.empty() || device.Inputs[0].Name != "Input 0")
							continue;

						for (size_t i = 0; i < device.Inputs.size(); ++i)
							if (device.Inputs[i].Name == "Input " + Decimal(i))
								device.Inputs[i].Name = "Input " + Decimal(i + 1);
						for (size_t w = 0; w < out.Wires.size(); ++w)
						{
							WireDescription &wire = out.Wires[w];
							if (wire.ToDevice == device.Value("patch_id") && wire.ToPortName == "Input " + wire.ToPort)
								wire.ToPortName = "Input " + Decimal(std::strtol(wire.ToPort.c_str(), NULL, 10) + 1);
						}
					}

				return true;
			}

			J *PropertyJSON(const PropertyDescription &property)
			{
				J *node = J::MakeObject();
				node->SetOwned("name", J::MakeString(property.Name));
				node->SetOwned("type", J::MakeString(property.Type));
				if (!property.PropertyClassName.empty())
					node->SetOwned("class", J::MakeString(property.PropertyClassName));
				const bool stringValue = property.Type == "string";

				for (std::map<std::string, std::string>::const_iterator it = property.Values.begin();
				     it != property.Values.end(); ++it)
					node->SetOwned(it->first, MakeScalar(it->second,
						stringValue && it->first == "value"));
				if (WriteArray(property, *node, 0, property.Children.size(), false))
					return node;

				if (!property.Children.empty() || property.Type == "complex")
				{
					J *children = J::MakeArray();
					const size_t count = property.Children.size();
					for (size_t i = 0; i < count;)
					{
						const PropertyDescription &first = property.Children[i];
						size_t end = i + 1;
						while (end < count)
						{
							const PropertyDescription &next = property.Children[end];
							if (first.Name != next.Name || first.Type != next.Type
								|| first.PropertyClassName != next.PropertyClassName)
								break;

							++end;
						}

						if (end - i > 1 && WriteArray(property, *children, i, end, true))
						{
							i = end;
							continue;
						}

						for (; i < end; ++i)
							children->AppendOwned(PropertyJSON(property.Children[i]));
					}

					node->SetOwned("values", children);
				}

				return node;
			}

			J *BodyJSON(const PatchDescription &definition);

			J *PortsJSON(const std::vector<PortName> &ports)
			{
				J *list = J::MakeArray();
				for (size_t i = 0; i < ports.size(); ++i)
				{
					J *port = J::MakeObject();
					port->SetOwned("name", J::MakeString(ports[i].Name));
					if (!ports[i].Type.empty())
						port->SetOwned("type", J::MakeString(ports[i].Type));
					list->AppendOwned(port);
				}

				return list;
			}

			J *SubPatchJSON(const DeviceDescription &device)
			{
				J *wrap = J::MakeObject();
				wrap->SetOwned("Mode", J::MakeString(SubPatchConfig::ModeSpelling(device.Config.Mode)));
				wrap->SetOwned("Voices", J::MakeNumber(Decimal(device.Config.Voices)));
				wrap->SetOwned("PolyOutput", J::MakeBoolean(device.Config.PolyOutput));

				if (SubPatchConfig::ModeSpelling(device.Config.Mode) == "Isolated")
				{
					wrap->SetOwned("Link", J::MakeString(SubPatchConfig::LinkSpelling(device.Config.Link)));
					if (device.Config.BufferFrames)
						wrap->SetOwned("BufferFrames", J::MakeNumber(Decimal(device.Config.BufferFrames)));
					if (!device.Config.LinkName.empty())
						wrap->SetOwned("LinkName", J::MakeString(device.Config.LinkName));
				}

				WritePanel(*wrap, device.Inner()->Panel);
				wrap->SetOwned("Patch", BodyJSON(*device.Inner()));

				if (!device.Binds.empty())
				{
					J *binds = J::MakeArray();
					for (size_t b = 0; b < device.Binds.size(); ++b)
					{
						J *bind = J::MakeObject();
						WriteBind(*bind, device, device.Binds[b]);
						binds->AppendOwned(bind);
					}

					wrap->SetOwned("Binds", binds);
				}

				return wrap;
			}

			J *DeviceJSON(const DeviceDescription &device)
			{
				J *node = J::MakeObject();
				node->SetOwned("patch_id", J::MakeString(device.Value("patch_id")));

				if (device.IsSubPatch())
				{
					node->SetOwned("name", J::MakeString("SubPatch"));
					node->SetOwned("SubPatch", SubPatchJSON(device));
				}
				else
				{
					node->SetOwned("id", J::MakeNumber(Decimal(std::strtol(device.Value("id").c_str(), NULL, 10))));
					node->SetOwned("name", J::MakeString(device.Value("name")));
				}

				const long version = std::strtol(device.Value("version").c_str(), NULL, 10);
				if (version != 0)
					node->SetOwned("version", J::MakeNumber(Decimal(version)));
				if (!device.Inputs.empty())
					node->SetOwned("inputs", PortsJSON(device.Inputs));
				if (!device.Outputs.empty())
					node->SetOwned("outputs", PortsJSON(device.Outputs));
				J *props = J::MakeArray();

				for (size_t i = 0; i < device.Properties.size(); ++i)
					props->AppendOwned(PropertyJSON(device.Properties[i]));
				node->SetOwned("properties", props);
				return node;
			}

			J *BodyJSON(const PatchDescription &definition)
			{
				J *body = J::MakeObject();
				Project::WriteDocument(*body, definition.Document);
				J *objects = J::MakeArray();
				std::set<long> reserved;
				std::map<std::string, long> relative;

				for (size_t o = 0; o < definition.Objects.size(); ++o)
					for (size_t d = 0; d < definition.Objects[o].Devices.size(); ++d)
					{
						const DeviceDescription &device = definition.Objects[o].Devices[d];
						if (device.Value("key").empty())
							reserved.insert(std::strtol(device.Value("id").c_str(), NULL, 10));
					}

				long next = 4096;
				for (size_t oi = 0; oi < definition.Objects.size(); ++oi)
				{
					const ObjectDescription &placed = definition.Objects[oi];
					J *object = J::MakeObject();
					J *gui = J::MakeObject();
					gui->SetOwned("x", J::MakeNumber(Decimal(std::strtol(placed.Value("x").c_str(), NULL, 10))));
					gui->SetOwned("y", J::MakeNumber(Decimal(std::strtol(placed.Value("y").c_str(), NULL, 10))));
					gui->SetOwned("collapsed", J::MakeBoolean(placed.Value("collapsed") == "true"));
					gui->SetOwned("text", J::MakeString(placed.Value("text")));

					if (placed.IsComment())
					{
						gui->SetOwned("type", J::MakeString("comment"));
						if (!placed.Value("patch_id").empty())
							gui->SetOwned("patch_id", J::MakeString(placed.Value("patch_id")));
					}

					if (!placed.State.empty())
					{
						J *state = J::MakeObject();
						for (std::map<std::string, StateValue>::const_iterator s = placed.State.begin();
							s != placed.State.end(); ++s)
							state->SetOwned(s->first, s->second.Type == StateValue::Number
														  ? J::MakeNumber(s->second.Text)
							    : s->second.Type == StateValue::Boolean ? J::MakeBoolean(s->second.Text == "true")
							    : J::MakeString(s->second.Text));
						gui->SetOwned("state", state);
					}

					object->SetOwned("gui", gui);
					J *list = J::MakeArray();

					for (size_t di = 0; di < placed.Devices.size(); ++di)
					{
						const DeviceDescription &device = placed.Devices[di];
						J *node = DeviceJSON(device);
						const std::string key = device.Value("key");

						if (!key.empty())
						{
							if (!relative.count(key))
							{
								while (reserved.count(next))
									++next;
								relative[key] = next++;
							}

							node->SetOwned("id", J::MakeNumber(Decimal(relative[key])));
						}

						list->AppendOwned(node);
					}

					object->SetOwned("devices", list);
					objects->AppendOwned(object);
				}

				body->SetOwned("objects", objects);
				if (!relative.empty())
				{
					J *names = J::MakeObject();
					for (std::map<std::string, long>::const_iterator i = relative.begin(); i != relative.end();
						++i)
						names->SetOwned(Decimal(i->second), J::MakeString(i->first));
					body->SetOwned("device_keys", names);
				}

				J *wires = J::MakeArray();
				for (size_t i = 0; i < definition.Wires.size(); ++i)
				{
					const WireDescription &wire = definition.Wires[i];
					J *node = J::MakeObject();
					node->SetOwned("from", J::MakeString(wire.FromDevice));
					node->SetOwned("output", J::MakeString(wire.FromPort));
					node->SetOwned("to", J::MakeString(wire.ToDevice));
					node->SetOwned("input", J::MakeString(wire.ToPort));
					if (!wire.FromPortName.empty())
						node->SetOwned("output_name", J::MakeString(wire.FromPortName));
					if (!wire.ToPortName.empty())
						node->SetOwned("input_name", J::MakeString(wire.ToPortName));
					wires->AppendOwned(node);
				}

				body->SetOwned("wires", wires);
				body->SetOwned("Voices", J::MakeNumber(Decimal((long)definition.Voices)));

				if (!definition.Values.empty())
				{
					J *host = J::MakeObject();
					for (std::map<std::string, std::string>::const_iterator it
						     = definition.Values.begin();
					     it != definition.Values.end(); ++it)
						host->SetOwned(it->first, J::MakeString(it->second));
					body->SetOwned("host", host);
				}

				if (!definition.Midi.empty())
					body->SetOwned("midi", MidiJSON(definition.Midi));
				return body;
			}
		}

		namespace
		{
			void SplitPath(const std::string &key, std::string &name, std::vector<size_t> &indices,
			               std::string &field)
			{
				const size_t dot = key.rfind('.');
				const std::string path = dot == std::string::npos ? key : key.substr(0, dot);
				field = dot == std::string::npos ? std::string() : key.substr(dot + 1);
				const size_t open = path.find('[');
				name = path.substr(0, open);
				indices.clear();
				for (size_t at = open; at != std::string::npos && at < path.size(); at = path.find('[', at + 1))
				{
					const size_t close = path.find(']', at);
					if (close == std::string::npos)
						break;

					indices.push_back((size_t)std::strtoul(path.c_str() + at + 1, NULL, 10));
				}
			}

			PropertyDescription &ChildAt(PropertyDescription &parent, size_t index)
			{
				parent.Type = "complex";
				if (parent.PropertyClassName.empty())
					parent.PropertyClassName = "VectorProperty";
				while (parent.Children.size() <= index)
				{
					PropertyDescription &blank = parent.AddChild();
					blank.Type = "numeric";
				}

				return parent.Children[index];
			}

			std::string OnOff(const std::string &text)
			{
				return text == "1" ? "on" : text == "0" ? "off" : text;
			}

			std::string ValueOf(const PropertyDescription &property)
			{
				const std::string &text = property.Value();
				if (property.Type != "string" && (text == "on" || text == "off"))
					return text == "on" ? "1" : "0";
				return text;
			}

			std::string TypeOf(const std::string &propertyClass)
			{
				if (propertyClass == "StringProperty")
					return "string";

				if (propertyClass == "NoteProperty")
					return "note";

				if (propertyClass == "VectorProperty" || propertyClass == "ComplexProperty"
				    || propertyClass == "ListProperty") return "complex";
				return "numeric";
			}

			void Flatten(const PropertyDescription &property, const std::string &path, Description &out)
			{
				if (!path.empty() && !property.Values.empty() && (property.Type == "complex" || !property.HasValue()))
				{
					out.AddTree(path, property.Type, property.PropertyClassName) = property;
					return;
				}

				if (property.Type == "complex" || !property.Children.empty())
				{
					for (size_t i = 0; i < property.Children.size(); ++i)
					{
						char index[32];
						std::snprintf(index, sizeof index, "[%u]", (unsigned)i);
						const PropertyDescription &child = property.Children[i];
						const bool holds = child.Type == "complex" || !child.Children.empty();

						if (!path.empty())
							out.Shaped(path + index, holds ? child.PropertyClassName : std::string(), child.Name);
						Flatten(child, path + index, out);
					}

					if (!path.empty() && path.find('[') == std::string::npos)
						out.Shaped(path, property.PropertyClassName, std::string());
					return;
				}

				if (path.empty())
				{
					out.Value(ValueOf(property));
					return;
				}

				out.Value(ValueOf(property)).Key(path, property.PropertyClassName);
				for (Fields::const_iterator it = property.Values.begin(); it != property.Values.end(); ++it)
					if (it->first != "value")
						out.Separator(" ").Value(it->second).Key(path + "." + it->first, property.PropertyClassName);
			}
		}

		void PatchFile::Properties(const Description &described, DeviceDescription &out)
		{
			const std::vector<std::string> &values = described.Values();
			const std::vector<std::string> &keys = described.Keys();
			const std::vector<std::string> &classes = described.Classes();

			const bool bare = !described.Named();
			bool versionSeen = false;

			for (size_t i = 0; i < values.size(); ++i)
			{
				if (keys[i].empty())
				{
					if (!versionSeen)
					{
						out.SetValue("version", values[i]);
						versionSeen = true;
					}
					else if (bare)
						out.AddProperty("", "string", "").SetValue(values[i]);
					continue;
				}

				std::string name, field;
				std::vector<size_t> indices;
				SplitPath(keys[i], name, indices, field);
				PropertyDescription *node = out.FindProperty(name);

				if (!node)
					node = &out.AddProperty(name, "numeric", "");
				for (size_t d = 0; d < indices.size(); ++d)
					node = &ChildAt(*node, indices[d]);
				if (const PropertyDescription *tree = described.Tree(i))
				{
					*node = *tree;
					if (!indices.empty())
						node->Name.clear();
					continue;
				}

				node->PropertyClassName = classes[i];
				node->Type = TypeOf(classes[i]);

				if (field.empty())
					node->SetValue(classes[i] == "ToggleProperty" ? OnOff(values[i]) : values[i]);
				else
					node->SetValue(field, values[i]);
			}

			const std::vector<Description::Shape> &shapes = described.Shapes();
			for (size_t s = 0; s < shapes.size(); ++s)
			{
				std::string name, field;
				std::vector<size_t> indices;
				SplitPath(shapes[s].Key, name, indices, field);
				PropertyDescription *node = out.FindProperty(name);

				if (!node && indices.empty() && field.empty() && TypeOf(shapes[s].Class) == "complex")
					node = &out.AddProperty(name, "complex", shapes[s].Class);
				for (size_t d = 0; node && d < indices.size(); ++d)
					node = indices[d] < node->Children.size() ? &node->Children[indices[d]] :
						(indices[d] == node->Children.size() && TypeOf(shapes[s].Class) == "complex"
										 ? &ChildAt(*node, indices[d])
										 : NULL);
				if (!node || !field.empty())
					continue;

				if (!shapes[s].Class.empty())
				{
					node->PropertyClassName = shapes[s].Class;
					if (TypeOf(shapes[s].Class) == "complex")
						node->Type = "complex";
				}

				if (!indices.empty())
					node->Name = shapes[s].Name;
			}
		}

		void PatchFile::Describe(const DeviceDescription &device, Description &out)
		{
			out = Description();
			if (device.HasValue("version"))
				out.Value(device.Value("version"));
			for (size_t i = 0; i < device.Properties.size(); ++i)
				Flatten(device.Properties[i], device.Properties[i].Name, out);
		}

		static void UpgradeNoteSnapMasks(PatchDescription &patch)
		{
			for (size_t o = 0; o < patch.Objects.size(); ++o)
			{
				for (size_t d = 0; d < patch.Objects[o].Devices.size(); ++d)
				{
					DeviceDescription &device = patch.Objects[o].Devices[d];
					if (device.Inner())
						UpgradeNoteSnapMasks(*device.Inner());
					if (device.Value("id") != "24" || (device.HasValue("version")
					    && device.Value("version") != "0" && device.Value("version") != "1"))
						continue;

					for (size_t i = 0; i < device.Properties.size(); ++i)
					{
						PropertyDescription &field = device.Properties[i];
						if (field.Name.empty() && i < 12)
						{
							field.Name = NoteSnapMask::LegacyPitch(i);
							field.Type = "numeric";
							field.PropertyClassName = "ToggleProperty";
						}
						else
							NoteSnapMask::UpgradeKey(field.Name);
					}

					device.SetValue("version", Decimal(NoteSnapMask::NamedMaskVersion));

					const std::string id = device.Value("patch_id");
					for (BoundPanel::Targets::iterator it = patch.Panel.Bindings.begin();
						it != patch.Panel.Bindings.end(); ++it)
					{
						if (it->second.Device == id)
						{
							NoteSnapMask::UpgradeKey(it->second.Property);
							NoteSnapMask::UpgradeControl(it->second.Control);
						}
					}

					for (size_t m = 0; m < patch.Midi.size(); ++m)
					{
						if (patch.Midi[m].Device == id)
							for (size_t b = 0; b < patch.Midi[m].Bindings.size(); ++b)
								NoteSnapMask::UpgradeControl(patch.Midi[m].Bindings[b].Control);
					}
				}
			}
		}

		static void UpgradeEventMaps(PatchDescription &patch)
		{
			std::set<std::string> converted;
			for (size_t i = 0; i < patch.Objects.size(); ++i)
			{
				ObjectDescription &object = patch.Objects[i];
				for (size_t n = 0; n < object.Devices.size(); ++n)
				{
					DeviceDescription &device = object.Devices[n];
					if (device.Value("id") != "17")
						continue;

					Core::Description old, roll;
					PatchFile::Describe(device, old);

					if (!Core::EventMapImport::Convert(old, roll))
						continue;

					device.SetValue("version", "5");
					device.SetValue("name", "Sequencer");

					if (object.Value("text") == "Unavailable")
						object.SetValue("text", "Sequencer");
					device.Properties.clear();
					device.Inputs.clear();
					device.Outputs.clear();
					PatchFile::Properties(roll, device);
					converted.insert(device.Value("patch_id"));
				}
			}

			for (size_t i = 0; i < patch.Wires.size(); ++i)
			{
				WireDescription &wire = patch.Wires[i];
				if (converted.count(wire.FromDevice))
				{
					wire.FromPortName.clear();
				}

				if (converted.count(wire.ToDevice))
				{
					wire.ToPortName.clear();
				}
			}
		}

		bool PatchFile::ReadBody(const J &body, PatchDescription &out, std::string &error)
		{
			error.clear();
			if (body.GetType() != J::Object)
			{
				error = "JSON patch root must be an object";
				return false;
			}

			PatchDescription built;
			if (!ReadBodyInto(body, built, error))
				return false;

			UpgradeNoteSnapMasks(built);
			UpgradeEventMaps(built);
			out.Swap(built);
			return true;
		}

		bool PatchFile::Read(const J &document, PatchDescription &out, std::string &error)
		{
			error.clear();
			if (document.GetType() != J::Object)
			{
				error = "JSON patch root must be an object";
				return false;
			}

			const J *format = document.Get("format");
			long found = 0;
			Version::Status status = Version::Check(ScalarText(format), Version::PatchKind,
				Version::ReadablePatch, found);
			if (status != Version::Current && status != Version::Older)
			{
				error = "patch: " + Version::Reason(status, Version::PatchKind, found,
					Version::ReadablePatch);
				return false;
			}

			return ReadBody(document, out, error);
		}

		bool PatchFile::ReadText(const std::string &text, PatchDescription &out,
			std::string &error)
		{
			error.clear();
			if (text.find('\0') != std::string::npos)
			{
				error = "Unescaped NUL in JSON input";
				return false;
			}

			const size_t start = text.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;
			Spumoni::JSONOwner root(Spumoni::ParseJSONText(text.substr(start), &error));
			if (!root.get())
				return false;
			return Read(*root.get(), out, error);
		}

		bool PatchFile::Text(const PatchDescription &definition, std::string &json,
			std::string &error)
		{
			error.clear();
			for (size_t w = 0; w < definition.Wires.size(); ++w)
			{
				const WireDescription &wire = definition.Wires[w];
				if (!definition.FindDevice(wire.FromDevice) || !definition.FindDevice(wire.ToDevice))
				{
					error = "Wire references unknown device '"
						+ (definition.FindDevice(wire.FromDevice) ? wire.ToDevice : wire.FromDevice) + "'";
					return false;
				}
			}

			Spumoni::JSONOwner root(BodyJSON(definition));
			root->SetOwned("format", J::MakeString(Version::PatchHeader()));
			root->SetOwned("version", J::MakeNumber(Decimal(Version::Patch)));
			json = root->Stringify(true);

			return true;
		}

		bool PatchFile::WriteFile(const PatchDescription &definition, const char *path,
			std::string &error)
		{
			error.clear();
			if (!path || !*path)
			{
				error = "No patch file path specified";
				return false;
			}

			std::string text;
			if (!Text(definition, text, error))
				return false;

			FILE *file = std::fopen(path, "wb");
			if (!file)
			{
				error = "Cannot write JSON patch";
				return false;
			}

			bool ok = std::fwrite(text.data(), 1, text.size(), file) == text.size();
			if (std::fclose(file) != 0)
				ok = false;
			if (!ok)
				error = "Error writing JSON patch";
			return ok;
		}

	}
}
