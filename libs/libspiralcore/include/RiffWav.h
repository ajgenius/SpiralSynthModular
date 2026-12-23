/*  SpiralSynth
 *  Copyleft (C) 2000 David Griffiths <dave@pawfal.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/ 

#ifndef WAVFILE
#define WAVFILE

#include <string>

#include <stdio.h>
#include "Sample.h"
using Spiral::Core::Sample;

#include "config.h"

#ifdef USE_LIBSNDFILE
#include <sndfile.h>
#endif

#ifndef USE_LIBSNDFILE
#if defined(__APPLE__) && defined(__MACH__)
// WAV headers use two-byte alignment, including on Intel and ARM Macs.
#pragma pack(push, 2)
#endif

struct CanonicalWavHeader
{
	char  RiffName[4];
	int   RiffFileLength;
	char  RiffTypeName[4];
	
	char  FmtName[4];
	int   FmtLength;
	short FmtTag;
	short FmtChannels;
	int   FmtSamplerate;
	int   FmtBytesPerSec;
	short FmtBlockAlign;
	short FmtBitsPerSample;
};

struct DataHeader
{
	char  DataName[4];
	int   DataLengthBytes;
};

#if defined(__APPLE__) && defined(__MACH__)
#pragma pack(pop)
#endif
#endif

namespace Spumoni
{
	class File;
}

class WavFile
{
public:
#ifdef USE_LIBSNDFILE
	WavFile() : m_File(NULL), m_FileHandle(NULL), m_BitsPerSample(16), m_CurSeekPos(0) {m_FileInfo.samplerate = 44100; m_FileInfo.format = 0;}
#else
	WavFile() : m_File(NULL), m_Samplerate(44100), m_BitsPerSample(16), m_DataStart(0) {}
#endif
	~WavFile() {Close();}	
	
	enum Mode{READ,WRITE};
	enum Channels{MONO,STEREO};
	
	int  Open(std::string FileName, Mode mode=READ, Channels channels=MONO);
	int  Close();

	static bool SaveSampleAsset(const std::string &path, const std::string &source, Sample &buffer, int rate);
	int  Save(Sample &data);
	int  Save(short *data, int Bytes);
	int  Save(float *left, float *right, int Length);

	int  Load(Sample &data) { return Load(data, 0, GetSize()); }
	// the file's next NumSamples, put in the sample from Start on
	int  Load(Sample &data, int Start, int NumSamples);
	int  Load(short *data);
	
	int  SeekToChunk(int Pos);
	int  LoadChunk(int NumSamples, Sample &ldata, Sample &rdata);

#ifdef USE_LIBSNDFILE
	int  GetSize() {return m_FileInfo.frames;} // in samples

	void SetSamplerate(int s) { m_FileInfo.samplerate=s; }
	int  GetSamplerate() { return m_FileInfo.samplerate; }

	void SetBitsPerSample(int s) { m_BitsPerSample=s; }
	int  GetBitsPerSample() { return m_BitsPerSample; }

	bool IsStereo() { return (m_FileInfo.channels > 1); }
	bool IsOpen() { return m_FileHandle!=NULL; }
	bool Recording() {return (m_FileHandle!=NULL);}
#else
	int  GetSize(); // in samples

	void SetSamplerate(int s) { m_Samplerate=s; }
	int  GetSamplerate() { return m_Header.FmtSamplerate; }

	void SetBitsPerSample(int s) { m_BitsPerSample=s; }
	int  GetBitsPerSample() { return m_Header.FmtBitsPerSample; }

	bool IsStereo() { return (m_Header.FmtChannels==2); }
	bool IsOpen() { return m_File!=NULL; }
	bool Recording() {return (m_File!=NULL);}
#endif		
private:
	Spumoni::File *m_File;
#ifdef USE_LIBSNDFILE
	SNDFILE *m_FileHandle;
	SF_INFO m_FileInfo;
	
	int m_BitsPerSample;

	sf_count_t m_CurSeekPos;
#else
	int m_Samplerate;
	int m_BitsPerSample;

	long m_DataStart;
	long m_CurSeekPos;
	
	CanonicalWavHeader m_Header;
	DataHeader m_DataHeader;
#endif
};

#endif
