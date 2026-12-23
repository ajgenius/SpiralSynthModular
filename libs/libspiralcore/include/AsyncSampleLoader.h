// Copyright (C) 2004 David Griffiths <dave@pawfal.org>
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.

#ifndef SAMPLELOADER_CLOCK
#define SAMPLELOADER_CLOCK

#include <deque>
#include <string>
#include "Sample.h"
#include "ThreadCompatibility.h"

class WavFile;

namespace Spiral
{
namespace Core
{

// Reads the devices' sample files, in a thread of its own and a piece of each
// at a time, so a long one doesn't hold the others up. A device never opens a
// file: it keeps a SampleLoad for one it wants whole, or a SampleStream for one
// it plays through.
class AsyncSampleLoader
{
public:
	static AsyncSampleLoader* Get();

	// Until everything asked for is in. Not for the audio thread.
	void Wait();

	// a file somebody wants, as the loading thread has it
	class LoadItem
	{
	protected:
		LoadItem();
		virtual ~LoadItem() {}

		// under the lock: see what the owner has asked for since
		virtual void Look() {}

		// not under the lock
		virtual void Open(const std::string &Filename) = 0;
		virtual bool Load() = 0; // the next piece, false when there are no more
		virtual void Free() {}   // what was loaded isn't needed

		// The owner can use what it asked for last.
		void Done() { m_Done.store(m_Loading, SSMCompat::Release); }

		int m_Loading;

	private:
		friend class AsyncSampleLoader;
		friend class SampleRequest;

		// under the lock
		std::string m_Filename;
		int  m_Asked;
		bool m_Wanted, m_Busy, m_Spent, m_Orphan;

		SSMCompat::Atomic<int> m_Done;
	};

private:
	friend class SampleRequest;

	AsyncSampleLoader();

	void AddToQueue(LoadItem *Item);
	void LoadLoop();
	static void *StartLoop(void *Loader);

	SSMCompat::Mutex m_Mutex;
	SSMCompat::Condition m_Changed;
	std::deque<LoadItem*> m_LoadQueue;
	bool m_Started;

	static AsyncSampleLoader *m_Singleton;
};

// The device's end of it, for the thread that runs the device. Only Wait() waits;
// the rest neither allocates nor holds the audio up.
class SampleRequest
{
public:
	// A name longer than 255 does allocate. Asking again forgets the last one,
	// but what arrived before that is good until the next one does.
	void Ask(const char *Filename);

	// True once for each time of asking: when it's in, or couldn't be opened.
	bool Arrived();
	bool IsOpen() const { return m_IsOpen; }

	const std::string &GetFilename() const { return m_Filename; } // as last asked for

	int  GetSize() const { return m_Size; } // in samples
	int  GetSamplerate() const { return m_Samplerate; }
	bool IsStereo() const { return m_IsStereo; }

	void Wait();

protected:
	class Item : public AsyncSampleLoader::LoadItem
	{
	public:
		Item();

		// for the owner, once it's done
		bool m_IsOpen, m_IsStereo;
		int  m_Size, m_Samplerate;

	protected:
		virtual ~Item();
		virtual void Open(const std::string &Filename);

		WavFile *m_File;
	};

	explicit SampleRequest(Item *NewItem);
	virtual ~SampleRequest();

	// Tell the loader, or leave it for next time if it has the lock.
	bool Send();
	virtual void Post();

	Item *m_Item;
	int  m_Asked, m_Current;
	bool m_Expected, m_Unsent, m_Spent;

private:
	SampleRequest(const SampleRequest &);
	SampleRequest &operator=(const SampleRequest &);

	std::string m_Filename;
	bool m_IsOpen, m_IsStereo;
	int  m_Size, m_Samplerate;
};

// a whole file, mixed to mono
class SampleLoad : public SampleRequest
{
public:
	// with a silent sample of the same length too, if the device needs one
	explicit SampleLoad(bool WithSilence=false);

	// Take what arrived. The old samples are kept in its place, as the editor
	// may be in the middle of copying them, until they're freed.
	void Swap(Sample &Data);
	void Swap(Sample &Data, Sample &Silence);
	void Free();

private:
	class Item;
	Item *Whole() const;

	bool m_KeepsOld;
};

}
}

#endif
