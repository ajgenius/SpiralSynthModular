// SPDX-License-Identifier: GPL-2.0-or-later
#include "PatchFile.h"
#include "FileVersion.h"
#include <set>
#include "JSON.h"
#include <sstream>

namespace Spiral
{
	namespace File
	{
		namespace
		{
			typedef Spumoni::JSON J;
			using namespace Core;

			J *PortList(const std::vector<PortName> &ports)
			{
				J *list = J::MakeArray();
				for (size_t i = 0; i < ports.size(); ++i)
				{
					J *port = J::MakeObject();
					port->SetOwned("Name", J::MakeString(ports[i].Name));
					if (!ports[i].Type.empty())
						port->SetOwned("Type", J::MakeString(ports[i].Type));
					list->AppendOwned(port);
				}

				return list;
			}

			std::string InstancePath(const std::string &parent, const std::string &id)
			{
				std::string path = parent + "/";
				for (size_t i = 0; i < id.size(); ++i)
				{
					if (id[i] == '/')
						path += "~1";
					else if (id[i] == '~')
						path += "~0";
					else
						path += id[i];
				}
				return path;
			}

			std::string NativeID(const DeviceDescription &device)
			{
				return device.IsSubPatch() ? "-1" : device.Value("id");
			}

			std::string EffectID(const DeviceDescription &device)
			{
				const PropertyDescription *effect = device.FindProperty("UNIQUE ID");
				return device.Value("id") == "22" && effect ? effect->Value() : std::string();
			}

			J *Shape(const PropertyDescription &property)
			{
				J *field = J::MakeObject();
				field->SetOwned("Type", J::MakeString(property.Type));
				if (!property.PropertyClassName.empty())
					field->SetOwned("Class", J::MakeString(property.PropertyClassName));

				if (property.Children.size())
				{
					J *items = J::MakeArray();
					std::set<std::string> seen;
					for (size_t i = 0; i < property.Children.size(); ++i)
					{
						const PropertyDescription &child = property.Children[i];
						J *item = Shape(child);
						if (!child.Name.empty())
							item->SetOwned("Name", J::MakeString(child.Name));
						if (seen.insert(item->Stringify(false)).second)
							items->AppendOwned(item);
						else
							delete item;
					}

					field->SetOwned("Items", items);
				}

				return field;
			}

			const char *const effectFields[] = { "Label", "Name", "Maker", NULL };

			J *Definition(const DeviceDescription &device)
			{
				J *entry = J::MakeObject();
				J *native = J::MakeObject();
				native->SetOwned("Name", J::MakeString(device.Value("name")));
				if (!device.Value("key").empty())
					native->SetOwned("Key", J::MakeString(device.Value("key")));
				else
					native->SetOwned("ID", J::MakeString(NativeID(device)));
				const std::string revision = device.Value("version");

				if (!revision.empty() && revision != "0")
					native->SetOwned("Version", J::MakeString(revision));
				entry->SetOwned("NativePlugin", native);

				const std::string effect = EffectID(device);
				if (!effect.empty())
				{
					J *external = J::MakeObject();
					external->SetOwned("Format", J::MakeString("ladspa"));
					external->SetOwned("ID", J::MakeString(effect));
					typedef std::map<std::string, std::string>::const_iterator Field;
					const Field saved = device.Values.find("effect.ID");

					if (saved == device.Values.end() || saved->second == effect)
					{
						for (size_t i = 0; effectFields[i]; ++i)
						{
							const Field value = device.Values.find(std::string("effect.") + effectFields[i]);
							if (value != device.Values.end() && !value->second.empty())
								external->SetOwned(effectFields[i], J::MakeString(value->second));
						}
					}

					entry->SetOwned("ExternalPlugin", external);
				}

				J *fields = J::MakeObject();
				for (size_t i = 0; i < device.Properties.size(); ++i)
				{
					const PropertyDescription *prop = &device.Properties[i];
					if (!prop->Name.empty())
						fields->SetOwned(prop->Name, Shape(*prop));
				}

				entry->SetOwned("Fields", fields);

				J *ports = J::MakeObject();
				ports->SetOwned("Inputs", PortList(device.Inputs));
				ports->SetOwned("Outputs", PortList(device.Outputs));
				entry->SetOwned("Ports", ports);

				return entry;
			}

			struct Contracts
			{
				J *Definitions;
				J *Instances;
				typedef std::map<std::string, const DeviceDescription *> ByPath;
				ByPath Devices;

				explicit Contracts(J &root)
				{
					Definitions = J::MakeObject();
					Instances = J::MakeObject();
					root.SetOwned("ContractRevision", J::MakeNumber("2"));
					root.SetOwned("DeviceDefinitions", Definitions);
					root.SetOwned("InstanceDefinitions", Instances);
				}

				void Gather(const PatchDescription &patch, const std::string &parent)
				{
					for (size_t o = 0; o < patch.Objects.size(); ++o)
					{
						for (size_t d = 0; d < patch.Objects[o].Devices.size(); ++d)
						{
							const DeviceDescription &device = patch.Objects[o].Devices[d];
							const std::string path = InstancePath(parent, device.Value("patch_id"));
							Devices[path] = &device;
							if (device.Inner())
								Gather(*device.Inner(), path);
						}
					}
				}

				void Write()
				{
					std::map<std::string, std::string> shapes;
					for (ByPath::const_iterator it = Devices.begin(); it != Devices.end(); ++it)
					{
						const std::string &path = it->first;
						J *entry = Definition(*it->second);
						const std::string shape = entry->Stringify(false);
						std::string &ref = shapes[shape];

						if (ref.empty())
						{
							ref = path;
							Definitions->SetOwned(ref, entry);
						}
						else
							delete entry;
						Instances->SetOwned(path, J::MakeString(ref));
					}
				}
			};

			const J *SavedLayout(const J &defs, const J *instances, const DeviceDescription &device,
				const std::string &path)
			{
				if (!instances)
				{
					if (device.IsSubPatch() || device.Value("id") == "22" || !device.Value("key").empty())
						return NULL;
					return defs.Get(device.Value("name"));
				}

				if (instances->GetType() != J::Object)
					return NULL;

				const J *ref = instances->Get(path);
				const J *entry = ref && ref->GetType() == J::String ? defs.Get(ref->Text()) : NULL;
				const J *native = entry ? entry->Get("NativePlugin") : NULL;
				const std::string key = device.Value("key");
				const J *identity = native ? native->Get(key.empty() ? "ID" : "Key") : NULL;

				if (!identity || identity->Text() != (key.empty() ? NativeID(device) : key))
					return NULL;

				const J *revision = native->Get("Version");
				const std::string version = device.Value("version");
				if ((revision ? revision->Text() : "0") != (version.empty() ? "0" : version))
					return NULL;

				const J *external = entry->Get("ExternalPlugin");
				const J *effect = external ? external->Get("ID") : NULL;
				if (external && (!external->Get("Format") || external->Get("Format")->Text() != "ladspa"))
					return NULL;

				if ((effect ? effect->Text() : std::string()) != EffectID(device))
					return NULL;
				return entry;
			}

			void SupplyPorts(const J *list, bool input, DeviceDescription &device)
			{
				if (!list || list->GetType() != J::Array)
					return;

				std::vector<PortName> &ports = input ? device.Inputs : device.Outputs;
				if (!ports.empty() && ports.size() != list->Size())
					return;

				for (size_t i = 0; i < list->Size(); ++i)
				{
					const J *spec = list->At(i);
					if (!spec || spec->GetType() != J::Object)
						continue;

					const J *name = spec->Get("Name");
					const J *type = spec->Get("Type");
					if (i >= ports.size())
						ports.resize(i + 1);
					PortName &port = ports[i];

					if (port.Name.empty() && name && name->GetType() == J::String)
						port.Name = name->Text();
					if ((!name || name->Text() == port.Name) && port.Type.empty() && type
						&& type->GetType() == J::String)
						port.Type = type->Text();
				}
			}

			void Supply(const J &defs, const J *instances, PatchDescription &patch, const std::string &parent)
			{
				for (size_t o = 0; o < patch.Objects.size(); ++o)
				{
					for (size_t d = 0; d < patch.Objects[o].Devices.size(); ++d)
					{
						DeviceDescription &device = patch.Objects[o].Devices[d];
						const std::string path = InstancePath(parent, device.Value("patch_id"));
						const J *entry = SavedLayout(defs, instances, device, path);
						const J *external = entry ? entry->Get("ExternalPlugin") : NULL;

						if (external && external->Get("ID"))
						{
							device.Values["effect.ID"] = external->Get("ID")->Text();
							for (size_t i = 0; effectFields[i]; ++i)
							{
								const J *field = external->Get(effectFields[i]);
								if (field && field->GetType() == J::String)
									device.Values[std::string("effect.") + effectFields[i]] = field->Text();
							}
						}

						const J *ports = entry ? entry->Get("Ports") : NULL;
						if (ports)
						{
							SupplyPorts(ports->Get("Inputs"), true, device);
							SupplyPorts(ports->Get("Outputs"), false, device);
						}

						if (device.Inner())
							Supply(defs, instances, *device.Inner(), path);
					}
				}
			}
		}

		void PatchFile::ApplySchema(const std::string &text, Core::PatchDescription &definition)
		{
			if (text.empty())
				return;
			Spumoni::JSONOwner root(Spumoni::ParseJSONText(text));
			const J *format = root.get() ? root->Get("format") : NULL;
			const J *defs = root.get() ? root->Get("DeviceDefinitions") : NULL;

			if (format && format->Text() == Version::SchemaHeader() && defs && defs->GetType() == J::Object)
				Supply(*defs, root->Get("InstanceDefinitions"), definition, "");
		}

		std::string PatchFile::Schema(const Core::PatchDescription &definition)
		{
			Spumoni::JSONOwner root(J::MakeObject());
			root->SetOwned("format", J::MakeString(Version::SchemaHeader()));
			root->SetOwned("Type", J::MakeString("Contract"));
			std::ostringstream version;
			version << Version::Patch;
			root->SetOwned("PatchFileVersion", J::MakeNumber(version.str()));
			root->SetOwned("Coverage", J::MakeString("Device property shapes and ports as the saved patch knew them."));
			J *policy = J::MakeObject();
			policy->SetOwned("File", J::MakeString("regenerate-on-save"));
			policy->SetOwned("Operation", J::MakeString("replace"));
			root->SetOwned("UpdatePolicy", policy);

			J *propertyTypes = J::MakeObject();
			static const char *builtin[] = {
				"string", "note", "event", "complex", "numeric", "ToggleProperty",
				"NoteProperty", "EventProperty", "VectorProperty", "ListProperty",
				"SignedProperty", "FloatProperty", "UnsignedProperty", NULL
			};
			for (size_t i = 0; builtin[i]; ++i)
				propertyTypes->SetOwned(builtin[i], J::MakeObject());
			root->SetOwned("PropertyTypes", propertyTypes);

			J *portTypes = J::MakeObject();
			portTypes->SetOwned("AudioPort", J::MakeObject());
			portTypes->SetOwned("ControlPort", J::MakeObject());
			portTypes->SetOwned("MusicalEventPort", J::MakeObject());
			root->SetOwned("PortTypes", portTypes);

			J *structure = J::MakeObject();
			structure->SetOwned("Document", J::MakeObject());
			structure->SetOwned("Patch", J::MakeObject());
			structure->SetOwned("Device", J::MakeObject());
			structure->SetOwned("Wire", J::MakeObject());
			root->SetOwned("Structure", structure);

			Contracts contracts(*root.get());
			contracts.Gather(definition, "");
			contracts.Write();

			return root->Stringify(true);
		}
	}
}