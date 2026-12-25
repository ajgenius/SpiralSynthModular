// Copyright (C) 2003 David Griffiths <dave@pawfal.org>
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

#include <string.h>
#include "NETypes.h"
#include "Sample.h"
#include <algorithm>
#include <climits>
#include <iostream>

using namespace Spiral::Core;

Allocator *Sample::m_Allocator = new MallocAllocator();

Sample::Sample(int Len) :
m_IsEmpty(true),
m_DataGranularity(1),
m_PluginSpecificData(NULL),
m_Data(NULL),
m_Length(0),
m_SampleType(AUDIO),
m_Frame(0)
{	
	if (Len) 
	{
		Allocate(Len);
	}
}


Sample::Sample(const Sample &rhs) :
m_IsEmpty(true),
m_DataGranularity(512),
m_PluginSpecificData(NULL),
m_Data(NULL),
m_Length(0),
m_SampleType(AUDIO),
m_Frame(0)
{
	*this=rhs;
}


Sample::Sample(const AudioType *S, int Len) :
m_IsEmpty(true),
m_DataGranularity(512),
m_PluginSpecificData(NULL),
m_Data(NULL),
m_Length(0),
m_SampleType(AUDIO),
m_Frame(0)
{
	assert(S);
	Allocate(Len);		
	memcpy(m_Data,S,GetLengthInBytes());
}


Sample::~Sample()
{
	Clear();
}


	
bool Sample::Allocate(int Size)
{
	Clear();
	
	m_Data = (AudioType*) m_Allocator->New(Size*sizeof(AudioType));
	m_Length=Size;
	
	memset(m_Data,0,GetLengthInBytes());
	
	return (m_Data);
}

void Sample::Clear()
{
	m_IsEmpty=true;
	if (m_Data)
	{
		m_Allocator->Delete((char*)m_Data);
		m_Length=0;
		m_Data=NULL;
	}
}

void Sample::Zero()
{
	m_IsEmpty=true;
	memset(m_Data,0,GetLengthInBytes());
}

void Sample::Swap(Sample &S)
{
	std::swap(m_IsEmpty,S.m_IsEmpty);
	std::swap(m_Data,S.m_Data);
	std::swap(m_Length,S.m_Length);
}

void Sample::Set(AudioType Val)
{
	m_IsEmpty=false;
	for (int n=0; n<m_Length; n++)
	{
		m_Data[n]=Val;
	}
}

void Sample::Insert(const Sample &S, int Pos)
{
	assert(Pos >= 0 && Pos <= m_Length);
	if (!S.m_Length || Pos < 0 || Pos > m_Length || S.m_Length > INT_MAX / (int)sizeof(AudioType) - m_Length)
		return;

	const int length = m_Length + S.m_Length;
	AudioType *data = (AudioType *)m_Allocator->New(length * sizeof(AudioType));

	if (Pos)
		std::copy(m_Data, m_Data + Pos, data);
	std::copy(S.m_Data, S.m_Data + S.m_Length, data + Pos);

	if (Pos < m_Length)
		std::copy(m_Data + Pos, m_Data + m_Length, data + Pos + S.m_Length);

	Clear();
	m_Data = data;
	m_Length = length;
	m_IsEmpty = false;
}

void Sample::Add(const Sample &S)
{
	Insert(S,GetLength());
}

void Sample::Mix(const Sample &S, int Pos)
{
	// do some checking	
	assert(Pos<GetLength());
	
	int ToPos=Pos;
	
	for (int FromPos=0; FromPos<S.GetLength(); FromPos++)
	{
		m_Data[ToPos]=m_Data[ToPos]+S[FromPos];
		
		ToPos++;
		if (ToPos >= GetLength())
			ToPos = 0;
	}
}

void Sample::Remove(int Start, int End)
{
	assert(0 <= Start && Start <= End && End <= m_Length);
	if (Start < 0 || End > m_Length || Start >= End)
		return;

	const int count = End - Start;
	const int removed = count - count % m_DataGranularity;

	if (removed == m_Length)
		Clear();
	else if (removed)
	{
		std::copy(m_Data + Start + removed, m_Data + m_Length, m_Data + Start);
		m_Length -= removed;
	}
}

void Sample::Reverse(int Start, int End)
{
	assert(0 <= Start && Start <= End && End <= m_Length);
	if (Start >= 0 && Start < End && End <= m_Length)
		std::reverse(m_Data + Start, m_Data + End);
}

void Sample::Move(int Dist)
{
	int Length=GetLength();
	AudioType *TempBuf = (AudioType*) m_Allocator->New(Length*sizeof(AudioType));
	int ToPos=0;
	int FromPos=Dist;
	
	if (FromPos<0) FromPos+=Length;
	if (FromPos>Length) FromPos-=Length;	
	
	// get the offset sample
	for (ToPos=0; ToPos<Length; ToPos++)
	{	
		TempBuf[ToPos]=m_Data[FromPos];
		FromPos++;
		if (FromPos>=Length) FromPos=0;
	}
	
	Clear();
	m_Data=TempBuf;
	m_Length=Length;	
}

void Sample::GetRegion(Sample &S, int Start, int End) const
{
	assert(0 <= Start && Start <= End && End <= m_Length);
	if (Start < 0 || Start > End || End > m_Length)
		return;

	int length = End - Start;
	length -= length % m_DataGranularity;
	S.Allocate(length);

	for (int i = 0; i < length; ++i)
		S.Set(i, m_Data[Start + i]);
}

void Sample::CropTo(int NewLength)
{
	assert (NewLength<GetLength());
	
	AudioType *temp = (AudioType*) m_Allocator->New(NewLength*sizeof(AudioType));
		
	for(int n=0; n<NewLength; n++)
	{
		temp[n]=m_Data[n];
	}
	
	Clear();
	m_Data=temp;	
	m_Length=NewLength;
}

// adds length amount of blank space
void Sample::Expand(int Length)
{
	Sample Temp(Length);
	Temp.Zero();
	
	Add(Temp);
}

// shrink the samle by length amount
void Sample::Shrink(int Length)
{
	int NewLength=GetLength()-Length;
	assert(NewLength>0 && NewLength<=GetLength());
	
	AudioType *temp = (AudioType*) m_Allocator->New(NewLength*sizeof(AudioType));
	
	for(int n=0; n<NewLength; n++)
	{
		temp[n]=m_Data[n];
	}
		
	Clear();
	m_Data=temp;	
	m_Length=NewLength;
}
