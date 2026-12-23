// SPDX-License-Identifier: GPL-2.0-or-later
#include "PatchProject.h"
#include "JSON.h"

namespace Spiral
{
	namespace File
	{
		typedef Spumoni::JSON J;

		namespace
		{
			bool LegacyAssetPath(const std::string &path)
			{
				return path.compare(0, 7, "assets/") == 0 || path.find("patch.spiral.legacy.ssm_files/") == 0;
			}

			typedef std::map<std::string, std::string> SampleAddresses;

			bool IsSampleField(const std::string &kind, const std::string &name)
			{
				return (kind == "281" && name == "FILENAME") || (kind == "26" && name == "FILE")
					|| (kind == "32" && name.size() == 5 && name.compare(0, 4, "FILE") == 0
						&& name[4] >= '0' && name[4] <= '7');
			}

			bool PromoteFile(const std::string &path, Spumoni::Folder &folder, const std::string &root,
				SampleAddresses &promoted, std::string &error)
			{
				if (!Spumoni::Container::SafeArchivePath(path))
				{
					error = "Invalid bundled sample path: " + path;
					return false;
				}

				if (!folder.IsFile(root + path) || promoted.count(path))
					return true;

				Spumoni::Store *store = folder.GetStore();
				if (!store)
				{
					error = "Cannot open shared sample store";
					return false;
				}

				std::string file, address;
				if (!folder.PathFor(root + path, file, error) || !store->PutFile(file, address, error))
					return false;

				promoted[path] = address;
				return true;
			}

			bool PromoteDevice(J &device, Spumoni::Folder &folder, const std::string &root,
				SampleAddresses &promoted, std::set<std::string> &addresses, std::string &error)
			{
				const J *id = device.Get("id");
				const J *external = device.Get("key");
				if (!id || (external && !external->Text().empty()))
					return true;

				const std::string kind = id->Text();
				if (kind != "26" && kind != "32" && kind != "281")
					return true;

				J *props = device.Get("properties");
				if (props && props->GetType() != J::Array)
					return true;

				std::set<std::string> explicitFields;
				for (size_t i = 0; props && i < props->Size(); ++i)
				{
					J *prop = props->At(i);
					const J *name = prop->Get("name"), *value = prop->Get("value");

					if (!name || !IsSampleField(kind, name->Text()))
						continue;

					explicitFields.insert(name->Text());
					if (!value || value->GetType() != J::String)
						continue;

					const std::string path = value->Text();
					if (Spumoni::Store::ValidAddress(path))
						addresses.insert(path);
					if (!LegacyAssetPath(path))
						continue;

					if (!PromoteFile(path, folder, root, promoted, error))
						return false;

					if (promoted.count(path))
						prop->SetOwned("value", J::MakeString(promoted[path]));
				}

				const J *instance = device.Get("patch_id");
				if (!instance || kind == "281" || instance->Text().empty()
					|| instance->Text().find_first_not_of("0123456789") != std::string::npos) return true;
				for (char slot = '0'; slot <= (kind == "32" ? '7' : '0'); ++slot)
				{
					const std::string key = kind == "32" ? std::string("FILE") + slot : "FILE";
					if (explicitFields.count(key))
						continue;

					const std::string dir = "patch.spiral.legacy.ssm_files/";
					std::string path = dir + (kind == "32" ? "PoshSampler" + instance->Text() + "_" + slot
						: "SpiralLoopSample" + instance->Text()) + ".wav";
					if (kind == "26" && !folder.IsFile(root + path))
						path = dir + "SpiralLoopSample26.wav";
					if (!PromoteFile(path, folder, root, promoted, error))
						return false;

					if (!promoted.count(path))
						continue;
					if (!props)
					{
						props = J::MakeArray();
						device.SetOwned("properties", props);
					}

					J *prop = J::MakeObject();
					prop->SetOwned("name", J::MakeString(key));
					prop->SetOwned("class", J::MakeString("StringProperty"));
					prop->SetOwned("type", J::MakeString("string"));
					prop->SetOwned("value", J::MakeString(promoted[path]));
					props->AppendOwned(prop);
				}

				return true;
			}

			bool PromoteSampleFields(J &patch, Spumoni::Folder &folder, const std::string &root,
				SampleAddresses &promoted, std::set<std::string> &addresses, std::string &error)
			{
				const J *objects = patch.Get("objects");
				if (!objects || objects->GetType() != J::Array)
					return true;

				for (size_t o = 0; o < objects->Size(); ++o)
				{
					const J *devices = objects->At(o)->Get("devices");
					if (!devices || devices->GetType() != J::Array)
						continue;

					for (size_t d = 0; d < devices->Size(); ++d)
					{
						J *device = const_cast<J *>(devices->At(d));
						const J *sub = device->Get("SubPatch");

						if (sub && sub->Get("Patch") && !PromoteSampleFields(*const_cast<J *>(sub->Get("Patch")),
							folder, root, promoted, addresses, error)) return false;
						if (!PromoteDevice(*device, folder, root, promoted, addresses, error))
							return false;
					}
				}

				return true;
			}

			void CollectLegacyPaths(const J &node, std::set<std::string> &used)
			{
				if (node.GetType() == J::String)
				{
					std::string path = node.Text();
					if (LegacyAssetPath(path) || path == "assets" || path == "patch.spiral.legacy.ssm_files")
					{
						while (!path.empty() && path[path.size() - 1] == '/')
							path.erase(path.size() - 1);
						used.insert(path);
					}
				}
				else if (node.GetType() == J::Object)
				{
					const std::vector<std::string> keys = node.Keys();
					for (size_t i = 0; i < keys.size(); ++i)
						CollectLegacyPaths(*node.Get(keys[i]), used);
				}
				else if (node.GetType() == J::Array)
					for (size_t i = 0; i < node.Size(); ++i)
						CollectLegacyPaths(*node.At(i), used);
			}

			bool StillUsesPath(std::string path, const std::set<std::string> &used)
			{
				while (!used.count(path))
				{
					const size_t slash = path.rfind('/');

					if (slash == std::string::npos)
						return false;

					path.erase(slash);
				}

				return true;
			}

			void OmitSample(const std::string &root, std::string path, Spumoni::Package::PreservedFiles &files)
			{
				for (;;)
				{
					files.Omitted.insert(root + path);
					const size_t slash = path.rfind('/');

					if (slash == std::string::npos)
						return;

					path.erase(slash);
				}
			}

			bool Digits(const std::string &text)
			{
				return !text.empty() && text.find_first_not_of("0123456789") == std::string::npos;
			}

			bool GeneratedWave(const std::string &path)
			{
				if (path.size() < 4 || path.substr(path.size() - 4) != ".wav")
					return false;

				const std::string name = path.substr(path.find('/') + 1);
				const size_t first = name.find('/');

				if (first == std::string::npos)
				{
					const std::string stem = name.substr(0, name.size() - 4);
					if (stem.compare(0, 16, "SpiralLoopSample") == 0)
						return Digits(stem.substr(16));

					const size_t slot = stem.rfind('_');
					return stem.compare(0, 11, "PoshSampler") == 0 && slot != std::string::npos && slot > 11
						&& Digits(stem.substr(11, slot - 11)) && slot + 2 == stem.size()
						&& stem[slot + 1] >= '0' && stem[slot + 1] <= '7';
				}

				const std::string owner = name.substr(0, first);
				const size_t last = name.rfind('/');

				if (first == last)
					return owner == "PoshSampler" || owner == "Stream" || owner == "SpiralLoop";

				const std::string field = name.substr(first + 1, last - first - 1);
				if (owner == "media")
					return Digits(field);

				const size_t serial = field.rfind('-');
				if (serial == std::string::npos || !Digits(field.substr(serial + 1)))
					return false;

				const std::string key = field.substr(0, serial);
				return IsSampleField("32", key) || IsSampleField("26", key) || IsSampleField("281", key);
			}

			bool FindOldCopies(Spumoni::Folder &folder, const std::string &root, const std::string &dir,
				const std::set<std::string> &addresses, const std::set<std::string> &used,
				Spumoni::Package::PreservedFiles &files, std::string &error)
			{
				if (!folder.IsDirectory(root + dir) || StillUsesPath(dir, used))
					return true;

				std::vector<std::string> entries;
				if (!folder.List(root + dir, entries))
				{
					error = "Cannot list bundled media in " + root + dir;
					return false;
				}

				for (size_t i = 0; i < entries.size(); ++i)
				{
					const std::string path = dir + "/" + entries[i];
					const std::string member = root + path;

					if (folder.IsDirectory(member))
					{
						if (!FindOldCopies(folder, root, path, addresses, used, files, error))
							return false;
					}
					else if (GeneratedWave(path) && !files.Omitted.count(member) && !StillUsesPath(path, used))
					{
						std::string file, address;
						if (!folder.PathFor(member, file, error)
							|| !Spumoni::Store::AddressOfFile(file, address, error))
							return false;

						if (addresses.count(address))
						{
							if (!folder.GetStore()->Verify(address, error))
								return false;

							OmitSample(root, path, files);
						}
					}
				}

				return true;
			}

			bool HistoricalPaths(Spumoni::Folder &folder, const std::string &root, std::set<std::string> &used,
				std::string &error)
			{
				std::string bytes;
				if (!folder.Read(root + "journal.json", bytes, error))
					return false;

				Spumoni::JSONOwner journal(Spumoni::ParseJSONText(bytes));
				const J *chain = journal.get() ? journal->Get("checkpoints") : NULL;

				if (!chain || chain->GetType() != J::Array)
					return false;

				for (size_t i = 0; i < chain->Size(); ++i)
				{
					const J *files = chain->At(i)->Get("files");
					const J *step = files ? files->Get("patch.spiral.json") : NULL;

					if (!step)
						continue;

					const J *deltaAddress = step->Get("patch");
					if (!deltaAddress || !folder.GetStore()->ReadBytes(deltaAddress->Text(), bytes, error))
						return false;

					Spumoni::JSONOwner delta(Spumoni::ParseJSONText(bytes));
					if (!delta.get() || !delta->Get("steps"))
						return false;

					CollectLegacyPaths(*delta.get(), used);
				}

				return true;
			}

		}

		bool Project::PrepareReplace(Spumoni::Folder &folder, const std::string &active,
			Spumoni::Package::PreservedFiles &files, std::string &error)
		{
			const std::string from = Spumoni::Package::BranchRoot(GetIdentity().ActiveBranchID);
			if (HasPatch()
				&& (folder.IsDirectory(from + "assets")
					|| folder.IsDirectory(from + "patch.spiral.legacy.ssm_files")))
			{
				Spumoni::JSONOwner live(Spumoni::ParseJSONText(m_Patch->Bytes(), &error));
				SampleAddresses promoted;
				std::set<std::string> addresses;

				if (!live.get() || !PromoteSampleFields(*live.get(), folder, from, promoted, addresses, error))
					return false;

				if (!promoted.empty())
					m_Patch->Set(live->Stringify(true));
			}

			const std::vector<std::string> branches = Spumoni::Package::ListBranches(folder);
			for (size_t i = 0; i < branches.size(); ++i)
			{
				const std::string root = Spumoni::Package::BranchRoot(branches[i]);
				const std::string patchFile = root + "patch.spiral.json";
				if (!folder.IsFile(patchFile) || (!folder.IsDirectory(root + "assets")
					&& !folder.IsDirectory(root + "patch.spiral.legacy.ssm_files")))
					continue;

				if (branches[i] == active)
				{
					files.MergeTrees.insert(root + "assets");
					files.MergeTrees.insert(root + "patch.spiral.legacy.ssm_files");
				}

				std::string bytes;
				if (!folder.Read(patchFile, bytes, error))
					return false;

				Spumoni::JSONOwner patch(Spumoni::ParseJSONText(bytes));
				if (!patch.get())
				{
					error = "Invalid named patch: " + patchFile;
					return false;
				}

				SampleAddresses promoted;
				std::set<std::string> addresses;

				if (!PromoteSampleFields(*patch.get(), folder, root, promoted, addresses, error))
					return false;

				if (promoted.empty() && addresses.empty())
					continue;

				if (!folder.GetStore())
				{
					error = "Cannot open shared sample store";
					return false;
				}

				std::set<std::string> used;
				CollectLegacyPaths(*patch.get(), used);

				if (folder.IsFile(root + "journal.json"))
				{
					std::string historyError;
					if (!HistoricalPaths(folder, root, used, historyError))
						continue;
				}

				for (SampleAddresses::const_iterator f = promoted.begin(); f != promoted.end(); ++f)
				{
					if (!StillUsesPath(f->first, used))
						OmitSample(root, f->first, files);
				}

				if (!promoted.empty() && branches[i] != active)
					files.Updated[patchFile] = patch->Stringify(true);
				if (!addresses.empty() && (!FindOldCopies(folder, root, "assets", addresses, used, files, error)
					|| !FindOldCopies(folder, root, "patch.spiral.legacy.ssm_files", addresses, used, files, error)))
					return false;
			}

			return true;
		}
	}
}
