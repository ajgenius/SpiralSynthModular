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

#include <algorithm>
#include <iostream>
#include <new>
#include "AsyncSampleLoader.h"
#include "RiffWav.h"

using namespace std;
using namespace Spiral::Core;
using namespace SSMCompat;

static const int NAME_LENGTH = 255;
static const int PIECE = 0x10000;

///////////////////////////////////////////////////////
// the loading thread

// Never deleted: the thread runs until the program ends.
AsyncSampleLoader *AsyncSampleLoader::m_Singleton=NULL;

AsyncSampleLoader* AsyncSampleLoader::Get()
{
	if (!m_Singleton) m_Singleton = new AsyncSampleLoader();
	return m_Singleton;
}

AsyncSampleLoader::AsyncSampleLoader() :
m_Started(false)
{
}

AsyncSampleLoader::LoadItem::LoadItem() :
m_Loading(0),
m_Asked(0),
m_Wanted(false),
m_Busy(false),
m_Spent(false),
m_Orphan(false),
m_Done(0)
{
	m_Filename.reserve(NAME_LENGTH);
}

void AsyncSampleLoader::AddToQueue(LoadItem *Item)
{
	Lock lock(m_Mutex);
	m_LoadQueue.push_back(Item);

	if (!m_Started)
	{
		pthread_t thread;
		m_Started = pthread_create(&thread,NULL,StartLoop,this) == 0;
		if (m_Started) pthread_detach(thread);
		else cerr<<"AsyncSampleLoader: can't start the loading thread"<<endl;
	}
}

void AsyncSampleLoader::Wait()
{
	Lock lock(m_Mutex);
	for (size_t n=0; m_Started && n<m_LoadQueue.size(); )
	{
		if (m_LoadQueue[n]->m_Wanted || m_LoadQueue[n]->m_Busy)
		{
			m_Changed.Wait(m_Mutex);
			n=0;
		}
		else n++;
	}
}

void *AsyncSampleLoader::StartLoop(void *Loader)
{
	static_cast<AsyncSampleLoader*>(Loader)->LoadLoop();
	return NULL;
}

void AsyncSampleLoader::LoadLoop()
{
	m_Mutex.Lock();
	for (;;)
	{
		bool idle=true;

		// Only this thread takes items off the queue, so while the lock is
		// let go they stay where they are.
		for (size_t n=0; n<m_LoadQueue.size(); )
		{
			LoadItem *item=m_LoadQueue[n];

			if (item->m_Orphan)
			{
				m_LoadQueue.erase(m_LoadQueue.begin()+n);
				m_Mutex.Unlock();
				delete item;
				m_Mutex.Lock();
				m_Changed.Wake();
				idle=false;
				continue;
			}

			n++;
			if (!item->m_Wanted) continue;

			const bool spent=item->m_Spent, open=item->m_Asked!=item->m_Loading;
			const string filename(open ? item->m_Filename.c_str() : "");
			item->m_Loading=item->m_Asked;
			item->m_Wanted=item->m_Spent=false;
			item->m_Busy=true;
			item->Look();
			m_Mutex.Unlock();

			if (spent) item->Free();
			if (open) item->Open(filename);
			const bool more=item->Load();

			m_Mutex.Lock();
			item->m_Busy=false;
			if (more) item->m_Wanted=true;
			if (!item->m_Wanted) m_Changed.Wake();

			// one that was passed already may have been asked for meanwhile
			idle=false;
		}

		if (idle) m_Changed.Wait(m_Mutex);
	}
}

///////////////////////////////////////////////////////
// the device's end

SampleRequest::Item::Item() :
m_IsOpen(false),
m_IsStereo(false),
m_Size(0),
m_Samplerate(0),
m_File(NULL)
{
}

SampleRequest::Item::~Item()
{
	delete m_File;
}

void SampleRequest::Item::Open(const string &Filename)
{
	delete m_File;
	m_File=new WavFile;
	m_IsOpen = !Filename.empty() && m_File->Open(Filename);
	m_IsStereo = m_IsOpen && m_File->IsStereo();
	m_Size = m_IsOpen ? m_File->GetSize() : 0;
	m_Samplerate = m_IsOpen ? m_File->GetSamplerate() : 0;
}

SampleRequest::SampleRequest(Item *NewItem) :
m_Item(NewItem),
m_Asked(0),
m_Current(0),
m_Expected(false),
m_Unsent(false),
m_Spent(false),
m_IsOpen(false),
m_IsStereo(false),
m_Size(0),
m_Samplerate(0)
{
	m_Filename.reserve(NAME_LENGTH);
	AsyncSampleLoader::Get()->AddToQueue(m_Item);
}

SampleRequest::~SampleRequest()
{
	// It may be in the middle of a piece, so the loader deletes it.
	AsyncSampleLoader *loader=AsyncSampleLoader::Get();
	Lock lock(loader->m_Mutex);
	m_Item->m_Orphan=true;
	loader->m_Changed.Wake();
}

void SampleRequest::Ask(const char *Filename)
{
	m_Filename.assign(Filename);
	m_Asked++;
	m_Expected=m_Unsent=true;
	Send();
}

bool SampleRequest::Send()
{
	if (!m_Unsent) return true;

	TryLock lock(AsyncSampleLoader::Get()->m_Mutex);
	if (lock.Acquired()) Post();
	return lock.Acquired();
}

void SampleRequest::Post()
{
	if (m_Item->m_Asked!=m_Asked)
	{
		m_Item->m_Filename.assign(m_Filename.data(),m_Filename.size());
		m_Item->m_Asked=m_Asked;
	}

	if (m_Spent) m_Item->m_Spent=true;
	m_Item->m_Wanted=true;
	m_Unsent=m_Spent=false;
	AsyncSampleLoader::Get()->m_Changed.Wake();
}

bool SampleRequest::Arrived()
{
	if (!m_Expected || !Send() || m_Item->m_Done.load(Acquire)!=m_Asked) return false;

	m_Expected=false;
	m_Current=m_Asked;
	m_IsOpen=m_Item->m_IsOpen;
	m_IsStereo=m_Item->m_IsStereo;
	m_Size=m_Item->m_Size;
	m_Samplerate=m_Item->m_Samplerate;
	return true;
}

void SampleRequest::Wait()
{
	AsyncSampleLoader *loader=AsyncSampleLoader::Get();
	Lock lock(loader->m_Mutex);
	if (m_Unsent) Post();
	while (loader->m_Started && (m_Item->m_Wanted || m_Item->m_Busy))
		loader->m_Changed.Wait(loader->m_Mutex);
}

///////////////////////////////////////////////////////
// whole files

class SampleLoad::Item : public SampleRequest::Item
{
public:
	explicit Item(bool WithSilence) : m_WithSilence(WithSilence), m_Loaded(0) {}

	Sample m_Data, m_Silence;

protected:
	virtual void Open(const string &Filename)
	{
		SampleRequest::Item::Open(Filename);
		Free();
		m_Loaded=0;
		if (!m_IsOpen) return;

		try
		{
			m_Data.Allocate(m_Size);
			if (m_WithSilence) m_Silence.Allocate(m_Size);
		}
		catch (const bad_alloc &)
		{
			cerr<<"SampleLoad: not enough memory for ["<<Filename<<"]"<<endl;
			Free();
			m_IsOpen=false;
		}
	}

	virtual bool Load()
	{
		if (!m_File) return false;

		// What can't be read stays silent.
		const int count=m_IsOpen ? min(PIECE,m_Size-m_Loaded) : 0;
		if (count>0 && m_File->Load(m_Data,m_Loaded,count))
		{
			m_Loaded+=count;
			if (m_Loaded<m_Size) return true;
		}

		delete m_File;
		m_File=NULL;
		Done();
		return false;
	}

	virtual void Free()
	{
		m_Data.Clear();
		m_Silence.Clear();
	}

private:
	bool m_WithSilence;
	int  m_Loaded;
};

SampleLoad::SampleLoad(bool WithSilence) :
SampleRequest(new Item(WithSilence)),
m_KeepsOld(false)
{
}

SampleLoad::Item *SampleLoad::Whole() const
{
	return static_cast<Item*>(m_Item);
}

void SampleLoad::Swap(Sample &Data)
{
	Data.Swap(Whole()->m_Data);
	m_KeepsOld=true;
}

void SampleLoad::Swap(Sample &Data, Sample &Silence)
{
	Swap(Data);
	Silence.Swap(Whole()->m_Silence);
}

void SampleLoad::Free()
{
	// If another is loading, it takes their place anyway.
	if (m_Expected || !m_KeepsOld) return;

	m_KeepsOld=false;
	m_Spent=m_Unsent=true;
	Send();
}
