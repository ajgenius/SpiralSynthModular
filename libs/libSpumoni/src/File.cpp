// SPDX-License-Identifier: GPL-2.0-or-later
// Spumoni::File — files on disk, over stdio, and files in memory.

#include "File.h"
#include "System.h"

#include <algorithm>
#include <cstring>

using namespace std;

namespace Spumoni
{

	// ---- On disk ----------------------------------------------------------

	namespace
	{
		class DiskFile : public File
		{
		public:
			explicit DiskFile(FILE *stream) : m_Stream(stream) {}

			virtual ~DiskFile()
			{
				Close();
			}

			virtual size_t Read(void *data, size_t size)
			{
				return m_Stream ? fread(data,1,size,m_Stream) : 0;
			}

			virtual size_t Write(const void *data, size_t size)
			{
				return m_Stream ? fwrite(data,1,size,m_Stream) : 0;
			}

			virtual bool Failed() const
			{
				return !m_Stream || ferror(m_Stream);
			}

			virtual bool Seek(uint64_t offset)
			{
				return m_Stream && System::Seek(m_Stream,offset,SEEK_SET);
			}

			virtual bool Tell(uint64_t &offset)
			{
				return m_Stream && System::Tell(m_Stream,offset);
			}

			// By going to the end and back, so bytes still buffered count.
			virtual bool Size(uint64_t &size)
			{
				uint64_t here;
				if(!Tell(here) || !System::Seek(m_Stream,0,SEEK_END)) return false;

				const bool ok=Tell(size);
				return Seek(here) && ok;
			}

			virtual bool Sync()
			{
				return m_Stream && System::Sync(m_Stream);
			}

			virtual bool Close()
			{
				if(!m_Stream) return true;

				FILE *stream=m_Stream;
				m_Stream=NULL;

				const bool ok=!ferror(stream);
				return fclose(stream)==0 && ok;
			}

		private:
			FILE *m_Stream;
		};
	}

	File *File::FromStream(FILE *stream)
	{
		return stream ? new DiskFile(stream) : NULL;
	}

	File *File::OpenRead(const string &path)
	{
		return FromStream(System::Open(path,"rb"));
	}

	File *File::OpenWrite(const string &path)
	{
		return FromStream(System::Open(path,"wb"));
	}

	// ---- In memory --------------------------------------------------------

	MemoryFile::MemoryFile():m_View(NULL),m_Position(0),m_Failed(false)
	{
	}

	MemoryFile::MemoryFile(const string &bytes):m_View(&bytes),m_Position(0),m_Failed(false)
	{
	}

	size_t MemoryFile::Read(void *data, size_t size)
	{
		const string &bytes=Bytes();
		if(m_Position>=bytes.size()) return 0;

		const size_t count=min(size,bytes.size()-m_Position);
		memcpy(data,bytes.data()+m_Position,count);
		m_Position+=count;
		return count;
	}

	size_t MemoryFile::Write(const void *data, size_t size)
	{
		if(m_View)
		{
			m_Failed=true;
			return 0;
		}

		if(!size) return 0;

		// A gap left by seeking past the end reads as zeros, as it would on disk.
		if(m_Position>m_Bytes.size()) m_Bytes.resize(m_Position);

		const size_t over=min(size,m_Bytes.size()-m_Position);
		m_Bytes.replace(m_Position,over,(const char*)data,size);
		m_Position+=size;
		return size;
	}

	bool MemoryFile::Seek(uint64_t offset)
	{
		if(offset>m_Bytes.max_size()) return false;

		m_Position=(size_t)offset;
		return true;
	}

	bool MemoryFile::Tell(uint64_t &offset)
	{
		offset=m_Position;
		return true;
	}

	bool MemoryFile::Size(uint64_t &size)
	{
		size=Bytes().size();
		return true;
	}

} // namespace Spumoni
