// SPDX-License-Identifier: GPL-2.0-or-later
// Content-addressed storage follows the Git loose-object idea, as discussed in
// GROK's research/cas/NOTES.md. This implementation includes no Git/Darcs code.
#include "Store.h"
#include "StoreSHA256.h"
#include "File.h"
#include "Folder.h"
#include "Identity.h"
#include "SpumoniOwner.h"

#include <cerrno>
#include <cstring>
#include <limits>

namespace
{
	using Spumoni::File;
	using Spumoni::PinnedDirectory;
	using Spumoni::System;

	typedef Spumoni::Owner<File>::Ptr OpenFile;

	bool Fail(const std::string &message, std::string &error)
	{
		error = message;
		return false;
	}

	bool SystemError(const std::string &message, std::string &error)
	{
		return Fail(message + ": " + strerror(errno), error);
	}

	bool ValidPath(const std::string &path)
	{
		return !path.empty() && path.find('\0') == std::string::npos;
	}

	// The stream just opened, or NULL when it did not open or is no regular file.
	File *RegularFile(FILE *stream, const char *failure, std::string &error)
	{
		if (!stream)
		{
			SystemError(failure, error);
			return NULL;
		}

		OpenFile file(File::FromStream(stream));
		System::Info info;

		if (!System::Inspect(stream, info))
			SystemError("Cannot inspect object input", error);
		else if (info.Type != System::RegularFile)
			Fail("Object input is not a regular file", error);
		else
			return file.release();

		return NULL;
	}

	bool ChildDirectory(const PinnedDirectory &parent, const std::string &name, bool create,
			    PinnedDirectory &child, std::string &error)
	{
		if (create && !parent.MakeDirectory(name) && errno != EEXIST)
			return SystemError("Cannot create object directory", error);

		if (!child.OpenChild(parent, name))
			return SystemError("Cannot open object directory", error);

		// Sync even an existing entry: another writer may just have created it.
		if (create && !parent.Sync())
			return SystemError("Cannot sync object directory", error);

		return true;
	}

	bool ObjectDirectory(const PinnedDirectory &root, const std::string &address, bool create,
			     PinnedDirectory &directory, std::string &error)
	{
		if (!root.IsOpen() || !Spumoni::Store::ValidAddress(address))
			return Fail("Store is not open or object address is invalid", error);

		PinnedDirectory scheme, first;

		return ChildDirectory(root, "sha256", create, scheme, error)
			&& ChildDirectory(scheme, address.substr(7, 2), create, first, error)
			&& ChildDirectory(first, address.substr(9, 2), create, directory, error);
	}

	File *OpenObject(const PinnedDirectory &root, const std::string &address, std::string &error)
	{
		PinnedDirectory directory;

		if (!ObjectDirectory(root, address, false, directory, error))
			return NULL;

		return RegularFile(directory.OpenFile(address.substr(11)), "Cannot open object", error);
	}

	bool WriteAll(File &file, const char *bytes, size_t size, std::string &error)
	{
		if (file.Write(bytes, size) != size)
			return SystemError("Cannot write object bytes", error);

		return true;
	}

	// Hash the exact bytes written. No second read of a mutable source path.
	bool Transfer(File &input, File *output, std::string &address, std::string &error)
	{
		Spumoni::StoreSHA256 hash;
		uint64_t total = 0;
		char bytes[65536];

		for (;;)
		{
			size_t count = input.Read(bytes, sizeof bytes);

			if (input.Failed())
				return SystemError("Cannot read object bytes", error);

			if (!count)
				break;

			// FIPS 180-4 represents the bit length in 64 bits.
			if (static_cast<uint64_t>(count) > (std::numeric_limits<uint64_t>::max() / 8) - total)
				return Fail("Object exceeds the SHA-256 message length", error);

			total += count;
			hash.update(bytes, count);

			if (output && !WriteAll(*output, bytes, count, error))
				return false;
		}

		uint8_t digest[32];
		hash.final(digest);
		address = "sha256:" + Spumoni::StoreSHA256::hex_of(digest);
		return true;
	}

	class StagingFile
	{
	public:
		explicit StagingFile(const PinnedDirectory &root):
		    Root(root)
		{
		}

		~StagingFile()
		{
			Bytes.reset();

			if (!Name.empty())
				Root.RemoveFile(Name);
		}

		bool Create(std::string &error)
		{
			// CreateReadOnly arbitrates threads and processes. Never open or remove
			// a colliding name, including abandoned files and planted symlinks.
			// Random, so that no two of them reach for the same one.
			for (int tries = 0; tries < 100; ++tries)
			{
				const std::string name = ".object-" + Spumoni::GenerateUUID();
				Bytes.reset(File::FromStream(Root.CreateReadOnly(name)));

				if (Bytes.get())
				{
					Name = name;
					return true;
				}

				if (errno != EEXIST)
					return SystemError("Cannot stage object", error);
			}

			return Fail("No free object staging name", error);
		}

		const PinnedDirectory &Root;
		OpenFile Bytes;
		std::string Name;	// empty until there is one, and once it is published

	private:
		StagingFile(const StagingFile &);
		StagingFile &operator=(const StagingFile &);
	};
}

Spumoni::Store::Store()
{
}

Spumoni::Store::~Store()
{
}

bool Spumoni::Store::Open(const std::string &directory, std::string &error)
{
	if (!ValidPath(directory))
		return Fail("Invalid object store directory path", error);

	const std::string path = Path::Trimmed(directory);

	if (!m_Root.Open(path))
		return SystemError("Cannot open object store", error);

	m_RootPath = path;
	error.clear();
	return true;
}

bool Spumoni::Store::ValidAddress(const std::string &address)
{
	if (address.size() != 71 || address.compare(0, 7, "sha256:") != 0)
		return false;

	for (size_t i = 7; i < address.size(); ++i)
	{
		char c = address[i];

		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return false;
	}

	return true;
}

namespace
{
	bool VerifyAt(const PinnedDirectory &root, const std::string &address, std::string &error)
	{
		OpenFile input(OpenObject(root, address, error));
		std::string actual;

		if (!input.get() || !Transfer(*input, NULL, actual, error))
			return false;

		if (actual != address)
			return Fail("Object bytes do not match their SHA-256 address", error);

		error.clear();
		return true;
	}

	// The staged bytes, hashed to `next`, become the object at that address.
	bool Publish(const PinnedDirectory &root, StagingFile &staged, const std::string &next,
		     std::string &address, std::string &error)
	{
		if (!staged.Bytes->Sync())
			return SystemError("Cannot sync staged object", error);

		PinnedDirectory directory;

		if (!ObjectDirectory(root, next, true, directory, error))
			return false;

		// Publishing never replaces an existing object. Concurrent writers can
		// share a verified winner; no lock or stale-lock recovery is needed.
		if (root.MoveNew(staged.Name, directory, next.substr(11)))
			staged.Name.clear();
		else
		{
			if (errno != EEXIST)
				return SystemError("Cannot publish object", error);

			if (!VerifyAt(root, next, error))
				return false;
		}

		if (!directory.Sync())
			return SystemError("Cannot sync published object", error);

		address = next;
		error.clear();
		return true;
	}
}

bool Spumoni::Store::PutFile(const std::string &source, std::string &address, std::string &error) const
{
	if (!m_Root.IsOpen() || !ValidPath(source))
		return Fail("Store is not open or input path is invalid", error);

	OpenFile input(RegularFile(System::OpenUnlinked(source), "Cannot open captured asset", error));

	if (!input.get())
		return false;

	StagingFile staged(m_Root);
	std::string next;

	if (!staged.Create(error) || !Transfer(*input, staged.Bytes.get(), next, error))
		return false;

	return Publish(m_Root, staged, next, address, error);
}

bool Spumoni::Store::AddressOfFile(const std::string &path, std::string &address, std::string &error)
{
	if (!ValidPath(path))
		return Fail("Invalid input path", error);

	OpenFile input(RegularFile(System::OpenUnlinked(path), "Cannot open asset", error));
	return input.get() && Transfer(*input, NULL, address, error);
}

std::string Spumoni::Store::AddressOf(const std::string &bytes)
{
	return "sha256:" + StoreSHA256::hash_bytes(bytes.data(), bytes.size());
}

bool Spumoni::Store::PutBytes(const std::string &bytes, std::string &address, std::string &error) const
{
	if (!m_Root.IsOpen())
		return Fail("Store is not open", error);

	StagingFile staged(m_Root);

	if (!staged.Create(error) || !WriteAll(*staged.Bytes, bytes.data(), bytes.size(), error))
		return false;

	return Publish(m_Root, staged, AddressOf(bytes), address, error);
}

bool Spumoni::Store::ReadBytes(const std::string &address, std::string &bytes, std::string &error) const
{
	OpenFile input(OpenObject(m_Root, address, error));

	if (!input.get())
		return false;

	std::string collected;
	char chunk[65536];

	for (;;)
	{
		size_t count = input->Read(chunk, sizeof chunk);

		if (input->Failed())
			return SystemError("Cannot read object bytes", error);

		if (!count)
			break;

		collected.append(chunk, count);
	}

	if (AddressOf(collected) != address)
		return Fail("Object bytes do not match their SHA-256 address", error);

	bytes.swap(collected);
	error.clear();
	return true;
}

bool Spumoni::Store::Verify(const std::string &address, std::string &error) const
{
	return VerifyAt(m_Root, address, error);
}

bool Spumoni::Store::Has(const std::string &address) const
{
	std::string ignored;
	OpenFile input(OpenObject(m_Root, address, ignored));
	return input.get() != NULL;
}

std::string Spumoni::Store::RelativePath(const std::string &address)
{
	if (!ValidAddress(address))
		return std::string();
	return "sha256/" + address.substr(7, 2) + "/" + address.substr(9, 2) + "/" + address.substr(11);
}

std::string Spumoni::Store::ObjectPath(const std::string &address) const
{
	if (!Has(address))
		return std::string();
	return m_RootPath + "/" + RelativePath(address);
}

bool Spumoni::Store::CopyFile(const std::string &address,
			      const std::string &destination, std::string &error) const
{
	if (!ValidPath(destination))
		return Fail("Invalid asset destination path", error);

	OpenFile input(OpenObject(m_Root, address, error));

	if (!input.get())
		return false;

	OpenFile output(File::FromStream(System::CreateNew(destination)));

	if (!output.get())
		return SystemError("Cannot create independent asset copy", error);

	std::string actual;
	bool ok = Transfer(*input, output.get(), actual, error);

	if (ok && actual != address)
		ok = Fail("Object bytes do not match their SHA-256 address", error);

	if (ok && !output->Sync())
		ok = SystemError("Cannot sync asset copy", error);

	if (!output->Close() && ok)
		ok = SystemError("Cannot close asset copy", error);

	if (!ok)
	{
		System::RemoveFile(destination);
		return false;
	}

	error.clear();
	return true;
}

// Ver 2: walk the on-disk sha256 object tree and feed every object file
// into the writer under the given archivePrefix (normally "assets").
// Keeps the two-level split layout so readers can locate objects by address.
bool Spumoni::Store::ExportObjects(Container::Writer &writer,
				   const std::string &archivePrefix,
				   std::string &error) const
{
	if (!m_Root.IsOpen())
		return Fail("Store is not open", error);

	std::string shaDir = Path::Join(m_RootPath, "sha256");
	if (!Path::IsDirectory(shaDir))
		return true; // nothing stored yet

	std::vector<std::string> first;
	if (!Path::List(shaDir, first))
		return true;

	for (size_t i = 0; i < first.size(); ++i)
	{
		std::string d1 = Path::Join(shaDir, first[i]);
		if (!Path::IsDirectory(d1)) continue;

		std::vector<std::string> second;
		if (!Path::List(d1, second)) continue;

		for (size_t j = 0; j < second.size(); ++j)
		{
			std::string d2 = Path::Join(d1, second[j]);
			if (!Path::IsDirectory(d2)) continue;

			std::vector<std::string> objs;
			if (!Path::List(d2, objs)) continue;

			for (size_t k = 0; k < objs.size(); ++k)
			{
				std::string objPath = Path::Join(d2, objs[k]);
				if (!Path::IsFile(objPath)) continue;

				// Preserve the store's internal sha256/ layout under the
				// archive prefix so that on extract + GetStore() the
				// reopened workspace sees a correct store root containing
				// sha256/XX/YY/...
				std::string arcName = archivePrefix;
				if (!arcName.empty() && arcName[arcName.size()-1] != '/')
					arcName += "/";
				arcName += "sha256/" + first[i] + "/" + second[j] + "/" + objs[k];

				if (!writer.AddFile(arcName, objPath, error))
					return false;
			}
		}
	}

	error.clear();
	return true;
}
