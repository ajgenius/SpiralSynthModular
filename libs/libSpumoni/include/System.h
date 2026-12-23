// SPDX-License-Identifier: GPL-2.0-or-later
// Spumoni::System — every call Spumoni makes to the operating system.
//
// Each platform fills this in with one source file, PosixSystem.cpp or
// WinSystem.cpp, and the build picks it. Nothing else in Spumoni includes a
// system header, so a new platform is one more file here and nothing anywhere
// else.
//
// Paths are UTF-8 with '/' between the names, on every platform. A call that
// fails leaves the reason in errno, on every platform.
#ifndef SPUMONI_SYSTEM_H
#define SPUMONI_SYSTEM_H

#include <cstddef>
#include <cstdio>
#include <ctime>
#include <stdint.h>
#include <string>
#include <vector>

namespace Spumoni
{

	class System
	{
	public:
		enum Kind { RegularFile, Directory, Special };

		struct Info
		{
			Kind Type;
			uint64_t Size;
		};

		// * A path from outside, with '/' between the names whatever it came
		//   with; and how much of it is the root, "/", which nothing can cut,
		//   create or go above.
		static std::string Slashes(const std::string &path);
		static size_t RootLength(const std::string &path);

		// * What is at a path. A link is Special, unless it is to be followed:
		//   then this is what it leads to.
		static bool Inspect(const std::string &path, bool follow, Info &status);
		static bool Inspect(FILE *file, Info &status);

		// * The names in a directory, in no order, without "." and "..".
		static bool List(const std::string &path, std::vector<std::string> &names);

		// * What is made is private to the user. RemoveFile removes a link,
		//   never what it leads to. Replace is one step: `to` is the old file
		//   or the new one, and never missing.
		static bool MakeDirectory(const std::string &path);
		static bool RemoveEmptyDirectory(const std::string &path);
		static bool RemoveFile(const std::string &path);
		static bool Replace(const std::string &from, const std::string &to);

		// * New, under a name nobody else has: the last six characters of the
		//   pattern are filled in.
		static FILE *MakeTemporaryFile(std::string &pattern);
		static bool MakeTemporaryDirectory(std::string &pattern);
		static std::string TemporaryRoot();

		// * Streams. OpenUnlinked refuses a link and does not wait on a pipe;
		//   CreateNew refuses a name that is taken.
		static FILE *Open(const std::string &path, const char *mode);
		static FILE *OpenUnlinked(const std::string &path);
		static FILE *CreateNew(const std::string &path);
		static bool Seek(FILE *file, uint64_t offset, int from);
		static bool Tell(FILE *file, uint64_t &offset);

		// * Everything written so far is on the disk itself.
		static bool Sync(FILE *file);

		// * Close the stream but keep its descriptor, for zlib; -1 for NULL.
		//   Close is for when zlib will not take it.
		static int Descriptor(FILE *file);
		static void Close(int descriptor);

		// * The one true path of something that exists; empty when it doesn't.
		static std::string Resolve(const std::string &path);

		// * Whether two names lead to one file, by a link or not.
		static bool SameFile(const std::string &one, const std::string &other);

		// * Whether "Name" and "name" are the same file here.
		static bool IgnoresCase();

		// * What comes between the folders in a list such as LADSPA_PATH.
		static char ListSeparator();

		// * Code loaded into the running program. What is in it stays its own,
		//   and is only ever found by asking for it here. Why one wouldn't open
		//   comes in words: errno can't say which other library it needed.
		static void *OpenLibrary(const std::string &path, std::string &error);
		static void *FindSymbol(void *library, const char *name);
		static void CloseLibrary(void *library);

		static void Random(void *bytes, size_t size);
		static std::string UserName();

		// * A setting from the environment, in UTF-8. False when it isn't set,
		//   which is not the same as being set to nothing.
		static bool Environment(const char *name, std::string &value);

		// * What the program was started with, made UTF-8 where main isn't
		//   given that. To be called with what main was given, before it is
		//   looked at.
		static void Arguments(int &count, char **&arguments);

		// * The program that is running, as one true path; empty where the
		//   system can't say, as OpenBSD can't.
		static std::string ProgramPath();

		// * Where files that go with programs are kept, each program's in a
		//   folder of its own: this user's, and those everyone here shares.
		//   The first is the one the system's own programs use.
		static std::string HomeFolder();
		static std::vector<std::string> UserDataFolders();
		static std::vector<std::string> SharedDataFolders();

		// * Where a program keeps this user's settings: "~/.name", or on
		//   Windows a file in the program's folder of the first one above.
		static std::string SettingsFile(const std::string &program, const std::string &name);
		static bool UTC(time_t when, struct tm &result);
	};

	// An open directory, for work that must stay inside it: whatever is put at
	// its path afterwards, this is still the directory that was opened. Neither
	// it nor anything in it is ever reached through a link.
	class PinnedDirectory
	{
	public:
		PinnedDirectory();
		~PinnedDirectory();

		// * False leaves whatever was open before.
		bool Open(const std::string &path);
		bool OpenChild(const PinnedDirectory &parent, const std::string &name);
		bool IsOpen() const;

		bool MakeDirectory(const std::string &name) const;
		bool RemoveFile(const std::string &name) const;

		// * Names made and moved so far are on the disk itself.
		bool Sync() const;

		// * CreateReadOnly gives the only stream that will ever write the file.
		FILE *OpenFile(const std::string &name) const;
		FILE *CreateReadOnly(const std::string &name) const;

		// * Move a file to a name in another directory. EEXIST when the name
		//   is taken: it is never replaced.
		bool MoveNew(const std::string &name, const PinnedDirectory &to, const std::string &newName) const;

	private:
		PinnedDirectory(const PinnedDirectory &);
		PinnedDirectory &operator=(const PinnedDirectory &);

		intptr_t m_Handle;	// -1 when there is none
		std::string m_Path;	// where the system has no calls that work from the handle
	};

} // namespace Spumoni

#endif
