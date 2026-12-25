// SPDX-License-Identifier: GPL-2.0-or-later
// Spumoni::File — one open file, wherever its bytes are: on disk or in memory.
//
// Everything that streams a package's bytes goes through this, so what reads
// or writes an entry never needs to know which kind it was handed.
//
// Paths are UTF-8 with '/' between the names, on every platform.
#ifndef SPUMONI_FILE_H
#define SPUMONI_FILE_H

#include <cstddef>
#include <cstdio>
#include <stdint.h>
#include <string>

namespace Spumoni
{

	class File
	{
	public:
		virtual ~File() {}

		// * A file on disk, or NULL with the reason in errno. The caller
		//   deletes it. OpenWrite starts it empty.
		static File *OpenRead(const std::string &path);
		static File *OpenWrite(const std::string &path);

		// * Take over a stream that is already open; NULL gives NULL.
		static File *FromStream(FILE *stream);

		// * How many bytes moved. A short read is the end of the file, unless
		//   Failed.
		virtual size_t Read(void *data, size_t size) = 0;
		virtual size_t Write(const void *data, size_t size) = 0;
		virtual bool Failed() const = 0;

		virtual bool Seek(uint64_t offset) = 0;
		virtual bool Tell(uint64_t &offset) = 0;
		virtual bool Size(uint64_t &size) = 0;

		// * Everything written so far is on the disk itself.
		virtual bool Sync() = 0;

		// * Finish with it. False when bytes already accepted by Write could
		//   not be kept; the destructor closes too, but cannot say so.
		virtual bool Close() = 0;

	protected:
		File() {}

	private:
		File(const File &);
		File &operator=(const File &);
	};

	// Bytes in memory: its own, to be filled, or somebody else's, read in place.
	class MemoryFile : public File
	{
	public:
		MemoryFile();

		// * Read only. The string must outlive the file, unchanged.
		explicit MemoryFile(const std::string &bytes);

		const std::string &Bytes() const { return m_View ? *m_View : m_Bytes; }

		virtual size_t Read(void *data, size_t size);
		virtual size_t Write(const void *data, size_t size);
		virtual bool Failed() const { return m_Failed; }
		virtual bool Seek(uint64_t offset);
		virtual bool Tell(uint64_t &offset);
		virtual bool Size(uint64_t &size);
		virtual bool Sync() { return !m_Failed; }
		virtual bool Close() { return !m_Failed; }

	private:
		const std::string *m_View;
		std::string m_Bytes;
		size_t m_Position;
		bool m_Failed;
	};

} // namespace Spumoni

#endif
