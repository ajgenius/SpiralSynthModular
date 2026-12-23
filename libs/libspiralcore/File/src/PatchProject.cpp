// SPDX-License-Identifier: GPL-2.0-or-later
#include "SpumoniOwner.h"
#include "PatchProject.h"
#include "PatchFile.h"
#include "License.h"

#include "JSON.h"
#include "Directory.h"
#include "FileVersion.h"
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif
#include <sstream>
#include <set>

namespace Spiral
{
	namespace File
	{
		void Project::Describe(Spumoni::JSON &root, const Spumoni::Identity &identity) const
		{
			root.SetOwned("format", Spumoni::JSON::MakeString(Version::ProjectHeader()));

			Spumoni::JSON *main = Spumoni::JSON::MakeObject();
			const bool positional = !HasPatch() && !Source().Empty();
			std::string header = positional ? "SpiralSynthModular File Ver 4" : Version::PatchHeader();

			if (HasPatch())
			{
				Spumoni::JSONOwner body(Spumoni::ParseJSONText(Patch().Bytes()));
				const Spumoni::JSON *saved = body.get() ? body->Get("format") : NULL;
				if (saved && saved->GetType() == Spumoni::JSON::String)
					header = saved->Text();
			}

			main->SetOwned("name", Spumoni::JSON::MakeString(positional ? Source().Name() : Patch().Name()));
			main->SetOwned("format", Spumoni::JSON::MakeString(header));
			root.SetOwned("main", main);

			Spumoni::JSON *application = Spumoni::JSON::MakeObject();
			application->SetOwned("name", Spumoni::JSON::MakeString("SpiralSynthModular"));
			application->SetOwned("version", Spumoni::JSON::MakeString(PACKAGE_VERSION));
			root.SetOwned("application", application);

				// The project's own title, credits and rights. Spumoni holds
				// them as opaque text because only this handler knows their
				// shape, and they are written beside the format rather than
				// under a key of their own: that is where the newer envelope
				// spells them. A project that claims none grows no keys.
				if (!identity.ApplicationMetadata.empty())
			{
				Spumoni::JSON *metadata =
					Spumoni::ParseJSONText(identity.ApplicationMetadata);
				if (metadata && metadata->GetType() == Spumoni::JSON::Object)
				{
					const std::vector<std::string> keys = metadata->Keys();
					for (size_t i = 0; i < keys.size(); ++i)
					{
							// This host owns the stamp. Carrying it over from
							// the stored text would write an older project's
							// version back out as if it were ours.
							if (keys[i] == "format" || keys[i] == "main"
							|| keys[i] == "application" || keys[i] == "version_control" || keys[i] == "package"
							|| keys[i] == "package_id" || keys[i] == "saved_at" || keys[i] == "current_branch"
							|| keys[i] == "names" || keys[i] == "branches" || keys[i] == "metadata")
							continue;
						if (const Spumoni::JSON *value = metadata->Get(keys[i]))
							root.SetOwned(keys[i], value->Duplicate());
					}
				}

				delete metadata;
			}

			if (!root.Get("author"))
			{
				Spumoni::JSON *author = Spumoni::JSON::MakeObject();
				author->SetOwned("username", Spumoni::JSON::MakeString(identity.AuthorUsername));
				author->SetOwned("source", Spumoni::JSON::MakeString("system"));
				root.SetOwned("author", author);
			}

			if (!root.Get("autosave"))
			{
				Spumoni::JSON *autosave = Spumoni::JSON::MakeObject();
				autosave->SetOwned("enabled", Spumoni::JSON::MakeBoolean(false));
				autosave->SetOwned("interval_seconds", Spumoni::JSON::MakeNumber("300"));
				root.SetOwned("autosave", autosave);
			}
		}

		bool Project::Accept(const Spumoni::JSON &root, Spumoni::Identity &, std::string &error) const
		{
			const Spumoni::JSON *application = root.Get("application");
			const Spumoni::JSON *name = application ? application->Get("name") : NULL;
			if (!name || name->GetType() != Spumoni::JSON::String || name->Text() != "SpiralSynthModular")
			{
				error = "project.spiral.json has invalid application information";
				return false;
			}

				// Earlier public drafts had application.name alone. A stamped
				// project must explicitly identify the payload this host reads.
				const Spumoni::JSON *format = root.Get("format");
			const Spumoni::JSON *main = root.Get("main");
			if (!format && !main)
				return true;

			const Spumoni::JSON *member = main ? main->Get("name") : NULL;
			const Spumoni::JSON *header = main ? main->Get("format") : NULL;
			long found = 0;
			const Version::Status project = format && format->GetType() == Spumoni::JSON::String
				? Version::Check(format->Text(), Version::ProjectKind, Version::ReadableProject, found)
				: Version::Foreign;
			if ((project != Version::Current && !(project == Version::Older && found >= 9))
				|| !member || member->GetType() != Spumoni::JSON::String
				|| !header || header->GetType() != Spumoni::JSON::String)
			{
				error = "Unsupported project version or main payload";
				return false;
			}

			long payload = 0;
			const Version::Status patch = Version::Check(header->Text(), Version::PatchKind,
				Version::ReadablePatch, payload);
			const bool positional = member->Text() == "patch.spiral.legacy.ssm"
				&& header->Text() == "SpiralSynthModular File Ver 4";
			const bool json = member->Text() == "patch.spiral.json"
				&& (patch == Version::Current || patch == Version::Older);
			if (!positional && !json)
			{
				error = "Unsupported main payload; this host reads positional Ver 4 and "
					+ Version::Header(Version::PatchKind, Version::ReadablePatch) + " or older packages";
				return false;
			}

			return true;
		}

		class SchemaPart : public Spumoni::SourcePart
		{
		public:
			explicit SchemaPart(const Spumoni::SourcePart &patch):
				Spumoni::SourcePart("schema.patch.spiral.json"), m_Patch(patch), m_Live(false) {}

			void DocumentChanged(const std::string &patch)
			{
				if (m_Patch.Bytes() == m_ImportedPatch)
					m_ImportedPatch = patch;
			}

			void UseLiveSchema(const Core::PatchDescription &definition)
			{
				UseImportedSchema(PatchFile::Schema(definition), m_Patch.Bytes());
				m_Live = true;
			}

			void UseImportedSchema(const std::string &schema, const std::string &patch)
			{
				m_Live = false;
				Set(schema);
				m_ImportedPatch = schema.empty() ? std::string() : patch;
			}

			virtual bool Store(Spumoni::Container::Writer &writer, const std::string &branchRoot,
				Spumoni::Store *, std::string &error)
			{
				if (m_Patch.Empty())
					return true;

				if (m_Live && !Bytes().empty() && m_Patch.Bytes() == m_ImportedPatch)
					return writer.AddMemory(branchRoot + Name(), Bytes(), error);

				Core::PatchDescription definition;
				if (!PatchFile::ReadText(m_Patch.Bytes(), definition, error))
					return false;

				if (!Bytes().empty() && m_Patch.Bytes() == m_ImportedPatch)
					PatchFile::ApplySchema(Bytes(), definition);
				return writer.AddMemory(branchRoot + Name(), PatchFile::Schema(definition), error);
			}

		private:
			const Spumoni::SourcePart &m_Patch;
			std::string m_ImportedPatch;
			bool m_Live;
		};

		// Plugins still take filesystem paths. Keep their sidecars in owned
		// scratch directories while the package stores them per branch.
		class Project::SidecarPart : public Spumoni::Part
		{
		public:
			SidecarPart() : m_Live(NULL), m_Staged(NULL) {}
			virtual ~SidecarPart() { Clear(); }
			virtual std::string Name() const { return "patch.spiral.legacy.ssm_files"; }
			virtual bool Required() const { return false; }

			void Clear()
			{
				delete m_Live;
				m_Live = NULL;
				m_SharedFiles.clear();
				Discard();
			}

			bool Begin(std::string &error, const std::string &copyFrom = std::string())
			{
#if __cplusplus >= 201103L
				std::unique_ptr<Spumoni::DiskFolder> fresh(new Spumoni::DiskFolder);
#else
				std::auto_ptr<Spumoni::DiskFolder> fresh(new Spumoni::DiskFolder);
#endif
				if (!fresh->Create("ssm-sidecars-", error))
					return false;

				if (!copyFrom.empty() && !Spumoni::Directory::CopyTree(copyFrom, fresh->Root(), error))
					return false;

				delete m_Live;
				m_Live = fresh.release();
				m_SharedFiles.clear();
				return true;
			}

			void Swap(SidecarPart &other)
			{
				std::swap(m_Live, other.m_Live);
				m_SharedFiles.swap(other.m_SharedFiles);
			}

			void SharedFiles(const std::set<std::string> &files)
			{
				m_SharedFiles = files;
			}

			std::string Directory() const { return m_Live ? m_Live->Root() + "/" : std::string(); }

			virtual bool Load(Spumoni::Folder &folder, const std::string &branchRoot,
				const std::string &, std::string &error)
			{
				Discard();
				m_Staged = new Spumoni::DiskFolder;
				return m_Staged->Create("ssm-sidecars-", error)
					&& Copy(folder, branchRoot + Name(), "", *m_Staged, error);
			}

			virtual void Commit()
			{
				delete m_Live;
				m_Live = m_Staged;
				m_Staged = NULL;
				m_SharedFiles.clear();
			}

			virtual void Discard()
			{
				delete m_Staged;
				m_Staged = NULL;
			}

			virtual bool Store(Spumoni::Container::Writer &writer, const std::string &branchRoot,
				Spumoni::Store *, std::string &error)
			{
				if (!m_Live)
					return true;

				if (!m_Live->MakeDirectory("", error))
					return false;
				return StoreChildren(writer, "", branchRoot + Name(), error);
			}

		private:
			bool StoreChildren(Spumoni::Container::Writer &writer, const std::string &parent,
				const std::string &archiveRoot, std::string &error) const
			{
				std::vector<std::string> names;
				if (!m_Live->List(parent, names))
				{
					error = "Cannot list patch sidecars";
					return false;
				}

				for (size_t i = 0; i < names.size(); ++i)
				{
					const std::string path = Spumoni::Path::Join(parent, names[i]);
					if (m_SharedFiles.count(path))
						continue;

					const std::string prefix = path + "/";
					const std::set<std::string>::const_iterator next = m_SharedFiles.lower_bound(prefix);

					if (next != m_SharedFiles.end() && next->compare(0, prefix.size(), prefix) == 0)
					{
						if (!StoreChildren(writer, path, archiveRoot, error))
							return false;
					}
					else if (!m_Live->ExportTree(writer, path, archiveRoot + "/" + path, error))
						return false;
				}

				return true;
			}

			static bool Copy(Spumoni::Folder &source, const std::string &from, const std::string &to,
				Spumoni::DiskFolder &target, std::string &error)
			{
				if (source.IsFile(from))
				{
					std::string path;
					return source.PathFor(from, path, error)
						&& Spumoni::Directory::CopyFile(path, target.Root() + "/" + to, error);
				}

				std::vector<std::string> names;
				if (!source.List(from, names) || !target.MakeDirectory(to, error))
				{
					if (error.empty())
						error = "Cannot read package sidecars: " + from;

					return false;
				}

				for (size_t i = 0; i < names.size(); ++i)
					if (!Copy(source, from + "/" + names[i], Spumoni::Path::Join(to, names[i]), target, error))
						return false;

				return true;
			}

			std::set<std::string> m_SharedFiles;
			Spumoni::DiskFolder *m_Live;
			Spumoni::DiskFolder *m_Staged;
		};

		typedef Spumoni::JSON J;

		static std::string StampedLicense(const std::string &license, const std::string &holder)
		// The full licence text beside the patch, when the rights ask for
		// it and this build has it. Nothing to load: the identifier in the
		// document is what is read back, the file is for whoever opens the
		// package by hand.
		{
			const std::string body = LicenseFullText(license);
			return body.empty() || holder.empty() ? body : "Copyright " + holder + "\n\n" + body;
		}

		static bool ResolveLicense(const std::string &license, const std::string &holder, bool bundle,
			std::string &ref, Spumoni::Folder *source, const std::string &branch,
			Spumoni::ObjectBytes &known, Spumoni::ObjectBytes &used, std::string &error)
		{
			std::string text;
			if (ref.empty())
			{
				if (!bundle)
					return true;

				text = StampedLicense(license, holder);
				if (text.empty())
					return true;
			}
			else if (Spumoni::Store::ValidAddress(ref))
			// What the save writes, or empty when there is nothing to.
			{
				if (!source)
				{
					const Spumoni::ObjectBytes::const_iterator i = known.find(ref);
					if (i == known.end())
					{
						error = "Missing bundled license " + ref;
						return false;
					}

					used[ref] = i->second;
					return true;
				}

				Spumoni::Store *store = source->GetStore();
				if (!store || !store->ReadBytes(ref, text, error))
				{
					error = "Cannot read bundled license " + ref + ": " + error;
					return false;
				}
			}
			else
			{
				if (!source || ref.compare(0, 9, "licenses/") != 0 || !Spumoni::Container::SafeArchivePath(ref))
				{
					error = "Invalid package license reference: " + ref;
					return false;
				}

				if (source->IsFile(branch + ref))
				{
					if (!source->Read(branch + ref, text, error))
						return false; }
				else
				{
					if (ref.substr(ref.find_last_of('/') + 1) == "LICENSE.txt")
						text = StampedLicense(license, holder);
					if (text.empty())
					{
						error = "Missing bundled license " + ref;
						return false; }
				}
			}

			ref = Spumoni::Store::AddressOf(text);
			known[ref] = text;
			used[ref] = text;
			return true;
		}

		static bool LicenseScopes(J &scope, Spumoni::Folder *source, const std::string &branch,
			Spumoni::ObjectBytes &known, Spumoni::ObjectBytes &used, std::string &error)
		{
			J *rights = scope.Get("Rights");
			if (rights && rights->GetType() == J::Object)
			{
				const J *license = rights->Get("License"), *holder = rights->Get("Copyright");
				const J *bundle = rights->Get("BundleText"), *file = rights->Get("LicenseFile");
				std::string ref = file ? file->Text() : std::string();

				if (!ResolveLicense(license ? license->Text() : "", holder ? holder->Text() : "",
					bundle && (bundle->AsBool() || bundle->Text() == "true"), ref, source, branch, known, used, error))
					return false;

				if (!ref.empty())
					rights->SetOwned("LicenseFile", J::MakeString(ref));
			}

			J *objects = scope.Get("objects");
			for (size_t i = 0; objects && objects->GetType() == J::Array && i < objects->Size(); ++i)
			{
				J *devices = objects->At(i)->Get("devices");
				for (size_t j = 0; devices && devices->GetType() == J::Array && j < devices->Size(); ++j)
				{
					J *box = devices->At(j)->Get("SubPatch");
					J *inner = box ? box->Get("Patch") : NULL;

					if (inner && !LicenseScopes(*inner, source, branch, known, used, error))
						return false;
				}
			}

			return true;
		}

			static bool LicenseDocument(std::string &json, Spumoni::Folder *source, const std::string &branch,
			Spumoni::ObjectBytes &known, Spumoni::ObjectBytes &used, std::string &error)
		{
			if (json.empty())
				return true;

			Spumoni::JSONOwner root(Spumoni::ParseJSONText(json));
			if (!root.get())
			{
				error = "Cannot read project document";
				return false; }

			if (!LicenseScopes(*root.get(), source, branch, known, used, error))
				return false;

			if (!used.empty())
				json = root->Stringify(true);
			return true;
		}

		bool Project::PrepareWorkspace(Spumoni::Folder &folder, Spumoni::Identity &identity,
			const std::string &branch, std::string &error)
		{
			Spumoni::ObjectBytes used;
			if (!LicenseDocument(identity.ApplicationMetadata, &folder, branch, m_Licenses, used, error))
				return false;

			const std::string path = branch + m_Patch->Name();
			if (!folder.IsFile(path))
				return true;

			std::string original;
				if (!folder.Read(path, original, error))
				return false;

			std::string patch = original;
			return LicenseDocument(patch, &folder, branch, m_Licenses, used, error)
				&& (patch == original || folder.Write(path, patch, error));
		}

		bool Project::PrepareSave(Spumoni::Identity &next, Spumoni::ObjectBytes &objects, bool metadataOnly,
			std::string &error)
		{
			if (!LicenseDocument(next.ApplicationMetadata, NULL, "", m_Licenses, objects, error))
				return false;

			if (!metadataOnly)
			{
				std::string patch = m_Patch->Bytes();
				if (!LicenseDocument(patch, NULL, "", m_Licenses, objects, error))
					return false;

				if (patch != m_Patch->Bytes())
				{
					static_cast<SchemaPart *>(m_Schema)->DocumentChanged(patch);
					m_Patch->Set(patch);
				}
			}

			return true;
		}

		bool Project::PrepareNewBranch(const Spumoni::Identity &next, Spumoni::ObjectBytes &objects,
				Spumoni::ObjectBytes &files, std::string &error)
			{
			if (!HasPatch())
				return true;

			typedef Spumoni::JSON J;
			Spumoni::JSONOwner patch(Spumoni::ParseJSONText(m_Patch->Bytes()));

			if (!patch.get() || patch->GetType() != J::Object)
			{
				error = "Cannot checkpoint an invalid patch";
				return false;
			}

			const std::string state = Spumoni::Store::AddressOf(patch->Stringify(true) + "\n");
			Spumoni::JSONOwner delta(J::MakeObject());
			J *steps = J::MakeArray();
			delta->SetOwned("steps", steps);
			J *set = J::MakeObject();
			steps->AppendOwned(set);
			set->SetOwned("op", J::MakeString("set"));
			set->SetOwned("path", J::MakeArray());
			set->SetOwned("before", J::MakeNull());
			set->SetOwned("after", patch->Duplicate());
			const std::string bytes = delta->Stringify(true) + "\n";
			const std::string address = Spumoni::Store::AddressOf(bytes);
			objects[address] = bytes;

		const std::string id = Spumoni::GenerateUUID();
			Spumoni::JSONOwner journal(J::MakeObject());
			journal->SetOwned("head", J::MakeString(id));
			J *chain = J::MakeArray();
			journal->SetOwned("checkpoints", chain);
			J *entry = J::MakeObject();
			chain->AppendOwned(entry);
			entry->SetOwned("id", J::MakeString(id));
			entry->SetOwned("parent_id", J::MakeNull());
			entry->SetOwned("label", J::MakeString(next.ActiveBranchName));
			entry->SetOwned("at", J::MakeString(Spumoni::Package::SaveTimeUTC()));
			J *parts = J::MakeObject();
			entry->SetOwned("files", parts);
			J *step = J::MakeObject();
			parts->SetOwned(m_Patch->Name(), step);
			step->SetOwned("patch", J::MakeString(address));
			step->SetOwned("state", J::MakeString(state));
			files["journal.json"] = journal->Stringify(true) + "\n";

			return true;
		}

		static Spumoni::Format ProjectFormat(const Spumoni::Package::Application &application)
		{
			Spumoni::Format format;
			format.ManifestName = "spumoni.json";
			format.MetadataName = "project.spiral.json";
			format.MetadataKey = "spiral";
			format.LegacyManifestName = "SSM.json";
			format.Application = &application;
			format.Extensions.push_back(".ssmp");
			format.WorkPrefix = "spiralsynthmodular-ssmp-";
			return format;
		}

		Project::Project(const std::string &path)
			: Spumoni::Project(ProjectFormat(*this))
			, m_Source(new Spumoni::SourcePart("patch.spiral.legacy.ssm"))
			, m_Patch(new Spumoni::SourcePart("patch.spiral.json"))
			, m_Schema(new SchemaPart(*m_Patch))
			, m_Sidecars(new SidecarPart)
		{
			AddPart(*m_Source);
			AddPart(*m_Patch);
			AddPart(*m_Schema);
			AddPart(*m_Sidecars);
			m_SourcePath = path;
		}

		Project::~Project()
		{
			delete m_Source;
			delete m_Patch;
			delete m_Schema;
			delete m_Sidecars;
		}

		void Project::OnReset()
		{
			m_Source->Clear();
			m_Patch->Clear();
			m_Schema->Clear();
			m_Sidecars->Clear();
		}

		namespace
		{
			struct SampleField
			{
				Core::DeviceDescription *Device;
				std::string Key;
				std::string Sidecar;
				SampleField(Core::DeviceDescription &device, const std::string &key, const std::string &sidecar)
					: Device(&device), Key(key), Sidecar(sidecar) {}
			};

			void SampleFields(Core::PatchDescription &patch, std::vector<SampleField> &fields)
			{
				for (size_t o = 0; o < patch.Objects.size(); ++o)
					for (size_t i = 0; i < patch.Objects[o].Devices.size(); ++i)
					{
						Core::DeviceDescription &device = patch.Objects[o].Devices[i];
						if (device.Inner())
							SampleFields(*device.Inner(), fields);
						if (!device.Value("key").empty())
							continue;

						const std::string kind = device.Value("id");
						const std::string id = Spumoni::Container::SafeName(
							device.Value(device.HasValue("sidecar_id") ? "sidecar_id" : "patch_id"), "device");
						if (kind == "26")
							fields.push_back(SampleField(device, "FILE", "SpiralLoopSample" + id + ".wav"));
						else if (kind == "281")
							fields.push_back(SampleField(device, "FILENAME", ""));
						else if (kind == "32")
							for (char slot = '0'; slot <= '7'; ++slot)
								fields.push_back(SampleField(device, std::string("FILE") + slot,
									"PoshSampler" + id + "_" + slot + ".wav"));
					}
			}

			const std::string sidecarPrefix = "patch.spiral.legacy.ssm_files/";

			bool StoreSample(Project &project, const std::string &path, std::string &address, std::string &error)
			{
				Spumoni::Store *store = project.Workspace() ? project.Workspace()->GetStore() : NULL;
				if (!store)
				{
					error = "Cannot open the shared sample store";
					return false;
				}

				return store->PutFile(path, address, error);
			}

			void RewriteSampleReferences(Spumoni::JSON &node, const std::map<std::string, std::string> &paths)
			{
				Spumoni::JSON *objects = node.Get("objects");
				for (size_t o = 0; objects && o < objects->Size(); ++o)
				{
					Spumoni::JSON *devices = objects->At(o)->Get("devices");
					for (size_t d = 0; devices && d < devices->Size(); ++d)
					{
						Spumoni::JSON &device = *devices->At(d);
						Spumoni::JSON *sub = device.Get("SubPatch");

						if (sub && sub->Get("Patch"))
							RewriteSampleReferences(*sub->Get("Patch"), paths);
						const Spumoni::JSON *id = device.Get("id");
						Spumoni::JSON *props = device.Get("properties");

						for (size_t p = 0; props && id && p < props->Size(); ++p)
						{
							Spumoni::JSON &prop = *props->At(p);
							const Spumoni::JSON *name = prop.Get("name"), *value = prop.Get("value");

							if (!name || !value)
								continue;

							const std::string &key = name->Text();
							if (!(id->Text() == "281" && key == "FILENAME")
								&& !(id->Text() == "26" && key == "FILE")
								&& !(id->Text() == "32" && key.size() == 5 && key.compare(0, 4, "FILE") == 0
									 && key[4] >= '0' && key[4] <= '7'))
								continue;

							const std::map<std::string, std::string>::const_iterator path = paths.find(value->Text());
							if (path != paths.end())
								prop.SetOwned("value", Spumoni::JSON::MakeString(path->second));
						}
					}
				}
			}

			bool ResolveSample(Project &project, const std::string &value, std::string &path, std::string &error)
			{
				path = value;
				Spumoni::Folder *folder = project.Workspace();

				if (value.find("assets/") == 0 || value.find(sidecarPrefix) == 0)
				{
					const std::string member =
						Spumoni::Package::BranchRoot(project.GetIdentity().ActiveBranchID) + value;
					if (!Spumoni::Container::SafeArchivePath(value) || !folder || !folder->IsFile(member))
					{
						error = "Bundled sample is missing or invalid: " + value;
						return false;
					}

					return folder->PathFor(member, path, error);
				}

				if (Spumoni::Store::ValidAddress(value))
				{
					Spumoni::Store *store = folder ? folder->GetStore() : NULL;
					if (!store || !store->Has(value))
					{
						error = "Shared sample is missing: " + value;
						return false;
					}

					path = store->ObjectPath(value);
				}

				return true;
			}
		}

		bool Project::ResolveSamples(Core::PatchDescription &patch, std::string &error)
		{
			std::vector<SampleField> fields;
			SampleFields(patch, fields);

			for (size_t i = 0; i < fields.size(); ++i)
			{
				Core::PropertyDescription *property = fields[i].Device->FindProperty(fields[i].Key);
				if (!property || !property->HasValue())
					continue;

				std::string path;
				if (!ResolveSample(*this, property->Value(), path, error))
					return false;

				property->SetValue(path);
			}

			return true;
		}

		bool Project::SetSamplePatch(Core::PatchDescription &patch, std::string &error)
		{
			std::string json;
			std::vector<SampleField> fields;
			std::set<std::string> sharedFiles;
			SampleFields(patch, fields);

			for (size_t i = 0; i < fields.size(); ++i)
			{
				const SampleField &field = fields[i];
				Core::PropertyDescription *property = field.Device->FindProperty(field.Key);
				std::string path;

				if (field.Sidecar.empty())
				{
					if (!property || !Spumoni::Path::IsFile(property->Value()))
						continue;

					path = property->Value();
				}
				else
				{
					if (!property)
						property = &field.Device->AddProperty(field.Key, "string", "StringProperty");
					path = SidecarDirectory() + field.Sidecar;
					if (!Spumoni::Path::IsFile(path))
					{
						property->SetValue("");
						continue;
					}

					sharedFiles.insert(field.Sidecar);
				}

				std::string address;
				if (!StoreSample(*this, path, address, error))
					return false;

				property->SetValue(address);
			}

			if (!PatchFile::Text(patch, json, error))
				return false;

			m_Sidecars->SharedFiles(sharedFiles);
			m_Patch->Set(json);
			static_cast<SchemaPart *>(m_Schema)->UseLiveSchema(patch);
			return true;
		}

		bool Project::ReadBranchContents(const std::string &path, std::string &error)
		{
			Project source(path);
			std::string patch, legacy, schema, sidecars;
			if (PathLooksLikePackage(path))
			{
				if (!source.OpenPackage("", error))
					return false;

				patch = source.Patch().Bytes();
				legacy = source.Source().Bytes();
				schema = source.Schema().Bytes();
				sidecars = source.SidecarDirectory();

				const DocumentSection sourceDocument = source.GetDocument();
				if (!patch.empty() && !sourceDocument.Empty())
				{
					Spumoni::JSONOwner body(Spumoni::ParseJSONText(patch));
					if (body.get())
					{
						DocumentSection document = ReadDocument(*body.get());
						document.Inherit(sourceDocument);
						WriteDocument(*body.get(), document);
						patch = body->Stringify(true);
					}
				}
			}
			else
			{
				if (!Spumoni::Path::ReadFile(path, legacy, error))
					return false;

				const size_t first = legacy.find_first_not_of(" \r\n\t");
				if (first != std::string::npos && legacy[first] == '{')
					patch.swap(legacy);
				sidecars = path + "_files";
			}

			if (patch.empty() && legacy.empty())
			{
				error = "The imported branch contains no patch";
				return false;
			}

			Core::PatchDescription checked;
			if (!patch.empty() && !PatchFile::ReadText(patch, checked, error))
				return false;

			SidecarPart staged;
			if (!staged.Begin(error, Spumoni::Path::IsDirectory(sidecars) ? sidecars : std::string()))
				return false;

			std::vector<SampleField> fields;
			SampleFields(checked, fields);
			std::map<std::string, std::string> paths;
			std::set<std::string> sharedFiles;

			for (size_t i = 0; i < fields.size() && source.HasPatch(); ++i)
			{
				Core::PropertyDescription *property = fields[i].Device->FindProperty(fields[i].Key);
				if (!property)
					continue;

				const std::string value = property->Value();
				const bool sidecar = value.find(sidecarPrefix) == 0;

				if (paths.count(value)
					|| (!sidecar && value.find("assets/") != 0 && !Spumoni::Store::ValidAddress(value)))
					continue;

				std::string path, address;
				if (!ResolveSample(source, value, path, error) || !StoreSample(*this, path, address, error))
					return false;

				paths[value] = address;
				if (sidecar)
					sharedFiles.insert(value.substr(sidecarPrefix.size()));
			}

			staged.SharedFiles(sharedFiles);
			if (!paths.empty())
			{
				Spumoni::JSONOwner body(Spumoni::ParseJSONText(patch));
				RewriteSampleReferences(*body.get(), paths);
				patch = body->Stringify(true);
			}

			IncludeLicenses(source);
			m_Sidecars->Swap(staged);
			m_Patch->Set(patch);
			m_Source->Set(legacy);
			static_cast<SchemaPart *>(m_Schema)->UseImportedSchema(schema, patch);

			return true;
		}

		bool Project::BeginSidecars(std::string &error)
		{
			return m_Sidecars->Begin(error);
		}

		std::string Project::SidecarDirectory() const
		{
			const std::string bundled = m_Sidecars->Directory();
			return bundled.empty() ? SourcePath() + "_files/" : bundled;
		}

		bool Project::PathLooksLikePackage(const std::string &path)
		{
			Project judge(path);
			return judge.LooksLikePackage(path) || judge.IsPackage(path);
		}

		namespace
		{
			// A string member, or nothing. A field stated as a number or an
			// object is not a string and is left unread rather than
			// stringified into something that was never written.
			std::string TextOf(const Spumoni::JSON *owner, const char *key)
			{
				const Spumoni::JSON *member = owner ? owner->Get(key) : NULL;
				return member && member->GetType() == Spumoni::JSON::String
					? member->Text() : std::string();
			}
		}

		DocumentSection Project::GetDocument() const
		{
			DocumentSection document;
			const std::string &text = GetIdentity().ApplicationMetadata;
			if (text.empty())
				return document;

			// The load keeps the metadata file's whole text, so this reads
			// the same keys the save path writes. A key the project does
			// not state stays empty, which Empty() reports as nothing to
			// show: an absent title is not an empty title.
			Spumoni::JSONOwner root(Spumoni::ParseJSONText(text));
			if (!root.get() || root->GetType() != Spumoni::JSON::Object)
				return document;

			return ReadDocument(*root.get());
		}

		DocumentSection Project::ReadDocument(const Spumoni::JSON &root)
		{
			DocumentSection document;
			document.Title = TextOf(&root, "Title");
			document.Description = TextOf(&root, "Description");
			document.SavedBy = TextOf(&root, "SavedBy");
			document.CreatedAt = TextOf(&root, "CreatedAt");
			document.SavedAt = TextOf(&root, "SavedAt");

			if (const Spumoni::JSON *rights = root.Get("Rights"))
			{
				document.Rights.Copyright = TextOf(rights, "Copyright");
				document.Rights.License = TextOf(rights, "License");
				const Spumoni::JSON *bundle = rights->Get("BundleText");
				document.Rights.BundleText = bundle
					&& bundle->GetType() == Spumoni::JSON::Boolean && bundle->AsBool();
				document.Rights.LicenseFile = TextOf(rights, "LicenseFile");
			}

			// Credits are a list of who did what. An entry naming nobody
			// says nothing, so it is dropped rather than shown as a blank
			// row with a role beside it.
			const Spumoni::JSON *credits = root.Get("Credits");
			if (credits && credits->GetType() == Spumoni::JSON::Array)
			{
				for (size_t i = 0; i < credits->Size(); ++i)
				{
					const Spumoni::JSON *entry = credits->At(i);
					if (!entry || entry->GetType() != Spumoni::JSON::Object)
						continue;

					Credit credit;
					credit.Name = TextOf(entry, "Name");
					credit.Role = TextOf(entry, "Role");
					if (!credit.Name.empty())
						document.Credits.push_back(credit);
				}
			}

			return document;
		}

		void Project::SetDocument(const DocumentSection &document)
		{
			typedef Spumoni::JSON J;
			std::string &text = GetIdentity().ApplicationMetadata;

			// Start from what is there, minus the document's own keys,
			// so a key this host does not know survives the round trip.
			// JSON has no erase: the object is rebuilt without them.
			J *root = J::MakeObject();
			if (!text.empty())
			{
				Spumoni::JSONOwner previous(Spumoni::ParseJSONText(text));
				if (previous.get() && previous->GetType() == J::Object)
				{
					const std::vector<std::string> keys = previous->Keys();
					for (size_t i = 0; i < keys.size(); ++i)
					{
						const std::string &key = keys[i];
						if (key == "Title" || key == "Description" || key == "SavedBy"
							|| key == "CreatedAt" || key == "SavedAt"
							|| key == "Credits" || key == "Rights")
							continue;
						if (const J *value = previous->Get(key))
							root->SetOwned(key, value->Duplicate());
					}
				}
			}

			DocumentSection authored = document;
			RightsSection &rights = authored.Rights;
			const RightsSection previous = GetDocument().Rights;

			if (rights.LicenseFile == previous.LicenseFile &&
				(rights.License != previous.License || rights.Copyright != previous.Copyright
					|| (previous.BundleText && !rights.BundleText)))
				rights.LicenseFile.clear();
			if (rights.BundleText && rights.LicenseFile.empty())
			{
				const std::string text = StampedLicense(rights.License, rights.Copyright);
				rights.BundleText = !text.empty();
				if (rights.BundleText)
				{
					rights.LicenseFile = Spumoni::Store::AddressOf(text);
					m_Licenses[rights.LicenseFile] = text;
				}
			}

			WriteDocument(*root, authored);

			text = root->Keys().empty() ? std::string() : root->Stringify(true);
			delete root;
		}

		void Project::WriteDocument(Spumoni::JSON &root, const DocumentSection &document)
		{
			typedef Spumoni::JSON J;
			// A field left empty grows no key.
			if (!document.Title.empty())
				root.SetOwned("Title", J::MakeString(document.Title));
			if (!document.Description.empty())
				root.SetOwned("Description", J::MakeString(document.Description));
			if (!document.SavedBy.empty())
				root.SetOwned("SavedBy", J::MakeString(document.SavedBy));
			if (!document.CreatedAt.empty())
				root.SetOwned("CreatedAt", J::MakeString(document.CreatedAt));
			if (!document.SavedAt.empty())
				root.SetOwned("SavedAt", J::MakeString(document.SavedAt));

			if (!document.Credits.empty())
			{
				J *credits = J::MakeArray();
				for (size_t i = 0; i < document.Credits.size(); ++i)
				{
					if (document.Credits[i].Name.empty())
						continue;
					J *credit = J::MakeObject();
					credit->SetOwned("Name", J::MakeString(document.Credits[i].Name));
					if (!document.Credits[i].Role.empty())
						credit->SetOwned("Role", J::MakeString(document.Credits[i].Role));
					credits->AppendOwned(credit);
				}

				root.SetOwned("Credits", credits);
			}

			const RightsSection &rights = document.Rights;
			// Bundling is a promise about the save. It is only made when
			// there is a text to keep it with, and the path recorded is
			// the one LicensePart writes.
			if (!rights.Empty())
			{
				J *section = J::MakeObject();
				if (!rights.Copyright.empty())
					section->SetOwned("Copyright", J::MakeString(rights.Copyright));
				if (!rights.License.empty())
					section->SetOwned("License", J::MakeString(rights.License));
				if (rights.BundleText)
					section->SetOwned("BundleText", J::MakeBoolean(true));
				if (!rights.LicenseFile.empty())
					section->SetOwned("LicenseFile", J::MakeString(rights.LicenseFile));
				root.SetOwned("Rights", section);
			}

		}

			// A project that claims nothing carries no metadata text at
			// all, which is what Empty() reads back as absent.
	}
}
