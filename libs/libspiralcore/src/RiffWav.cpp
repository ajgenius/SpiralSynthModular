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

#include <iostream>
#include <fstream>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <stdint.h>
#include <math.h>
#include <algorithm>
#include "RiffWav.h"
#include "Directory.h"
#include "Folder.h"
#include <cstring>
#include "Compatibility.h"
#include "File.h"
//#include "SpiralInfo.h"

//#define TRACE_OUT

using namespace std;
using Spumoni::File;

#ifdef USE_LIBSNDFILE
static sf_count_t file_length(void *file)
{
	uint64_t size;
	return static_cast<File*>(file)->Size(size) ? static_cast<sf_count_t>(size) : -1;
}

static sf_count_t file_seek(sf_count_t offset, int whence, void *file)
{
	uint64_t from = 0;
	if (whence == SEEK_CUR && !static_cast<File*>(file)->Tell(from)) return -1;
	if (whence == SEEK_END && !static_cast<File*>(file)->Size(from)) return -1;

	const sf_count_t to = static_cast<sf_count_t>(from) + offset;
	return to >= 0 && static_cast<File*>(file)->Seek(to) ? to : -1;
}

static sf_count_t file_read(void *data, sf_count_t bytes, void *file)
{
	return static_cast<File*>(file)->Read(data, bytes);
}

static sf_count_t file_write(const void *data, sf_count_t bytes, void *file)
{
	return static_cast<File*>(file)->Write(data, bytes);
}

static sf_count_t file_tell(void *file)
{
	uint64_t offset;
	return static_cast<File*>(file)->Tell(offset) ? static_cast<sf_count_t>(offset) : -1;
}

static SF_VIRTUAL_IO FileCalls = { file_length, file_seek, file_read, file_write, file_tell };
#else
const long WAV_HEADER_BYTES = sizeof(CanonicalWavHeader) + sizeof(DataHeader);
const long RIFF_HEADER_BYTES = 8;
const long WRITING = -1;

#ifdef WORDS_BIGENDIAN
#define SWAPSHORT(a) (a)=(((a)<<8)|(((a)>>8)&0xff))
#define SWAPINT(a) (a)=(((a)&0x000000ff)<<24)|(((a)&0x0000ff00)<<8)|(((a)&0x00ff0000)>>8)|(((a)&0xff000000)>>24)
#define SWAPFLOAT(a) swap_be_to_le_float(&a)
#else
#define SWAPSHORT(a)
#define SWAPINT(a)
#define SWAPFLOAT(a)
#endif

static bool write_chunk_size(File *file, long offset, uint32_t bytes)
{
	SWAPINT(bytes);
	return file->Seek(offset) &&
	       file->Write(&bytes, sizeof(bytes)) == sizeof(bytes);
}

static bool fits_wave(uint64_t end)
{
	const uint64_t padded = end + (end & 1);
	return padded <= LONG_MAX && padded - RIFF_HEADER_BYTES <= 0xffffffffUL;
}

static bool finish_wave(File *file)
{
	uint64_t end;
	if (!file->Tell(end) || end < (uint64_t)WAV_HEADER_BYTES || !fits_wave(end) || file->Failed())
		return false;

	const unsigned long dataBytes = end - WAV_HEADER_BYTES;
	const unsigned long padding = dataBytes & 1;
	const unsigned long riffBytes = end - RIFF_HEADER_BYTES + padding;

	// Only the outer RIFF size includes the alignment byte.
	if (padding && file->Write("", 1) != 1)
		return false;

	return write_chunk_size(file, 4, riffBytes) &&
	       write_chunk_size(file, WAV_HEADER_BYTES - 4, dataBytes);
}

static void swap_be_to_le_float(float *a)
{
	float tmp;
	char *src, *dst;
	
 	src = (char*)a;
	dst = (char*)&tmp;
	dst[0] = src[3];
	dst[1] = src[2];
	dst[2] = src[1];
	dst[3] = src[0];
	*a = tmp;
}

static void write_float_as_16bit_short(float v, File *file)
{
	short value = 0;
	if (v >= 1.f)
		value = SHRT_MAX;
	else if (v <= -1.f)
		value = SHRT_MIN;
	else if (SSMCompat::IsFinite(v))
		value = static_cast<short>(std::min<long>(SHRT_MAX, lrintf(v * 32768.f)));

	SWAPSHORT(value);
	file->Write(&value,2);
}

static void write_float_as_24bit_int(float v, File *file)
{
	char data[3];

	#ifdef WORDS_BIGENDIAN
		data[0] = (int)(v*0x7FFFFF) >> 16;
		data[1] = ((int)(v*0x7FFFFF) >> 8);
		data[2] = ((int)(v*0x7FFFFF));
	#else
		data[0] = (int)(v*0x7FFFFF);
		data[1] = ((int)(v*0x7FFFFF) >> 8);
		data[2] = ((int)(v*0x7FFFFF) >> 16);
	#endif

	file->Write(data,3);
}

static void write_float_as_32bit_float(float v, File *file)
{
	float value=v;
	SWAPFLOAT(v);
	file->Write(&v,4);
}
#endif

int WavFile::Open(string FileName, Mode mode, Channels channels)
{
#ifdef USE_LIBSNDFILE
	if (m_FileHandle!=NULL)
	{
		cerr<<"WavFile: File already open ["<<FileName<<"]"<<endl;
		return 0;
	}
	
	if (mode==WRITE) {
		if (channels==STEREO)
			m_FileInfo.channels = 2;
		else
  			m_FileInfo.channels = 1;
  
		switch (m_BitsPerSample) {
			case 8 :
				m_FileInfo.format = SF_FORMAT_WAV | SF_FORMAT_PCM_S8; 
				break;

			case 16 :
				m_FileInfo.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16; 
				break;

			case 24 :
				m_FileInfo.format = SF_FORMAT_WAV | SF_FORMAT_PCM_24; 
				break;

			case 32 :
				m_FileInfo.format = SF_FORMAT_WAV | SF_FORMAT_FLOAT; 
				break;
  
			default :
				m_FileInfo.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16;
		}		
	} else
		m_FileInfo.format = 0;
	
	m_File = (mode==WRITE) ? File::OpenWrite(FileName) : File::OpenRead(FileName);
	if (m_File != NULL)
		m_FileHandle = sf_open_virtual (&FileCalls, (mode==WRITE)?SFM_WRITE:SFM_READ, &m_FileInfo, m_File);

	if (m_FileHandle == NULL)
	{
		delete m_File;
		m_File = NULL;
		cerr<<"WavFile: File ["<<FileName<<"] does not exist"<<endl;
		return 0;
	}

	if (mode == WRITE)
	{
		sf_command(m_FileHandle, SFC_SET_UPDATE_HEADER_AUTO, NULL, SF_TRUE);
		if ((m_FileInfo.format & SF_FORMAT_SUBMASK) == SF_FORMAT_PCM_16)
			sf_command(m_FileHandle, SFC_SET_CLIPPING, NULL, SF_TRUE);
	}

	return 1;
#else
	if (m_File!=NULL)
	{
		cerr<<"WavFile: File already open ["<<FileName<<"]"<<endl;
		return 0;
	}

	if (mode==WRITE) m_File = File::OpenWrite (FileName);
	else m_File = File::OpenRead (FileName);

	if (m_File == NULL)
	{
		cerr<<"WavFile: File ["<<FileName<<"] does not exist"<<endl;
		return 0;
	}

	m_DataStart = mode == WRITE ? WRITING : 0;
	if (mode==WRITE)
	{
		m_Header.RiffName[0]='R';
		m_Header.RiffName[1]='I';
		m_Header.RiffName[2]='F';
		m_Header.RiffName[3]='F';

		m_CurSeekPos = WAV_HEADER_BYTES;
		m_Header.RiffFileLength = WAV_HEADER_BYTES - RIFF_HEADER_BYTES;

		m_Header.RiffTypeName[0]='W';
		m_Header.RiffTypeName[1]='A';
		m_Header.RiffTypeName[2]='V';
		m_Header.RiffTypeName[3]='E';

		m_Header.FmtName[0]='f';
		m_Header.FmtName[1]='m';
		m_Header.FmtName[2]='t';
		m_Header.FmtName[3]=' ';

		m_Header.FmtLength=0x00000010; // length of fmt data (16 bytes)
		
		if (WavFile::m_BitsPerSample==32)
			m_Header.FmtTag=0x0003;        // Format tag: 3 = IEEE FLOAT32
		else
			m_Header.FmtTag=0x0001;        // Format tag: 1 = PCM
			
		if (channels==STEREO) 
			m_Header.FmtChannels=2;
		else 
			m_Header.FmtChannels=1;
			
		m_Header.FmtSamplerate=WavFile::m_Samplerate;

		m_Header.FmtBitsPerSample=WavFile::m_BitsPerSample;//(WavFile::m_BitsPerSample==24)?32:WavFile::m_BitsPerSample;
		m_Header.FmtBlockAlign=m_Header.FmtChannels*m_Header.FmtBitsPerSample/8;
		m_Header.FmtBytesPerSec=m_Header.FmtSamplerate*m_Header.FmtBlockAlign;

		m_DataHeader.DataName[0]='d';
		m_DataHeader.DataName[1]='a';
		m_DataHeader.DataName[2]='t';
		m_DataHeader.DataName[3]='a';

		m_DataHeader.DataLengthBytes=0;

		SWAPINT(m_Header.RiffFileLength);
		SWAPINT(m_Header.FmtLength);
		SWAPSHORT(m_Header.FmtTag);
		SWAPSHORT(m_Header.FmtChannels);
		SWAPINT(m_Header.FmtSamplerate);
		SWAPINT(m_Header.FmtBytesPerSec);
		SWAPSHORT(m_Header.FmtBlockAlign);
		SWAPSHORT(m_Header.FmtBitsPerSample);
		SWAPINT(m_DataHeader.DataLengthBytes);

		if (m_File->Write(&m_Header, sizeof(m_Header)) != sizeof(m_Header) ||
		    m_File->Write(&m_DataHeader, sizeof(m_DataHeader)) != sizeof(m_DataHeader))
		{
			delete m_File;
			m_File = NULL;
			return 0;
		}

		return 1;
	}
	else
	if (mode==READ)
	{
		uint64_t here;

		m_File->Read(&m_Header,sizeof(CanonicalWavHeader));

		SWAPINT(m_Header.RiffFileLength);
		SWAPINT(m_Header.FmtLength);
		SWAPSHORT(m_Header.FmtTag);
		SWAPSHORT(m_Header.FmtChannels);
		SWAPINT(m_Header.FmtSamplerate);
		SWAPINT(m_Header.FmtBytesPerSec);
		SWAPSHORT(m_Header.FmtBlockAlign);
		SWAPSHORT(m_Header.FmtBitsPerSample);

		WavFile::m_BitsPerSample=m_Header.FmtBitsPerSample;
		WavFile::m_Samplerate=m_Header.FmtSamplerate;

		#ifdef TRACE_OUT
		cerr<<FileName<<endl;
		cerr<<"RiffFileLength "<<m_Header.RiffFileLength<<endl;
		cerr<<"FmtLength "<<m_Header.FmtLength<<endl;
		cerr<<"FmtTag "<<m_Header.FmtTag<<endl;
		cerr<<"FmtChannels "<<m_Header.FmtChannels<<endl;
		cerr<<"FmtSamplerate "<<m_Header.FmtSamplerate<<endl;
		cerr<<"FmtBytesPerSec "<<m_Header.FmtBytesPerSec<<endl;
		cerr<<"FmtBlockAlign "<<m_Header.FmtBlockAlign<<endl;
		cerr<<"FmtBitsPerSample "<<m_Header.FmtBitsPerSample<<endl;
		#endif

		// skip the rest of the fmt header if necissary
		if (m_Header.FmtLength>16)
		{
			if (m_File->Tell(here)) m_File->Seek(here+m_Header.FmtLength-16);
		}

		size_t got = m_File->Read(&m_DataHeader,sizeof(DataHeader));

		SWAPINT(m_DataHeader.DataLengthBytes);

		while (m_DataHeader.DataName[0]!='d' ||
			   m_DataHeader.DataName[1]!='a' ||
			   m_DataHeader.DataName[2]!='t' ||
			   m_DataHeader.DataName[3]!='a')
		{
			// crawl through the rest of the propriatory headers
			// if we need to to try and get to the data header
			if (got < sizeof(DataHeader) || !m_File->Tell(here) || !m_File->Seek(here-(sizeof(DataHeader)-1)))
			{
				delete m_File;

				m_File = NULL;
				cerr<<"WavFile: File open error, wrong format ["<<FileName<<"]"<<endl;
				return 0;
			}

			got = m_File->Read(&m_DataHeader,sizeof(DataHeader));
		}

		if (!m_File->Tell(here))
		{
			delete m_File;

			m_File = NULL;
			return 0;
		}

		m_DataStart=here;
		m_CurSeekPos=m_DataStart;

		uint64_t size;
		const int frameBytes = m_Header.FmtChannels * (m_Header.FmtBitsPerSample / 8);
		if (m_DataHeader.DataLengthBytes < 0) m_DataHeader.DataLengthBytes = 0;
		if (frameBytes > 0 && m_File->Size(size)
		    && m_DataHeader.DataLengthBytes > (int64_t)size - m_DataStart)
		{
			const int64_t available = std::max<int64_t>(0, (int64_t)size - m_DataStart);
			m_DataHeader.DataLengthBytes = (int)(available - available % frameBytes);
		}

		#ifdef TRACE_OUT
		cerr<<m_DataHeader.DataName[0]<<m_DataHeader.DataName[1]<<
		      m_DataHeader.DataName[2]<<m_DataHeader.DataName[3]<<endl;
		cerr<<"DataLengthBytes "<<m_DataHeader.DataLengthBytes<<endl;
		#endif

		// check we have a wav file here
		if (m_Header.RiffName[0]=='R' &&
			m_Header.RiffName[1]=='I' &&
			m_Header.RiffName[2]=='F' &&
			m_Header.RiffName[3]=='F')
		{
			return 1;
		}

		delete m_File;

		m_File = NULL;
		cerr<<"WavFile: File open error, wrong format ["<<FileName<<"]"<<endl;
		return 0;
	}
	return 0;
#endif
}

int WavFile::Close()
{
#ifdef USE_LIBSNDFILE
	if (m_FileHandle==NULL)
	{
		return 0;
	}

	sf_close(m_FileHandle);

	m_FileHandle=NULL;
	delete m_File;
	m_File=NULL;
	return 1;
#else
	if (m_File==NULL)
	{
		return 0;
	}

	const bool complete = m_DataStart != WRITING || finish_wave(m_File);
	const bool closed = m_File->Close();
	delete m_File;
	m_File = NULL;
	return complete && closed;
#endif
}

bool WavFile::SaveSampleAsset(const string &path, const string &source, Sample &buffer, int rate)
{
	WavFile original;
	if (!source.empty() && Spumoni::Path::IsFile(source) && original.Open(source, READ)
		&& original.GetSize() == buffer.GetLength() && buffer.GetLength() > 0)
	{
		Sample decoded(buffer.GetLength());
		if (original.Load(decoded) && !std::memcmp(buffer.GetBuffer(), decoded.GetBuffer(), buffer.GetLengthInBytes()))
		{
			string error;
			return Spumoni::Path::IsSame(source, path) || Spumoni::Directory::CopyFile(source, path, error);
		}
	}

	WavFile output;
	output.SetSamplerate(rate);
	return output.Open(path, WRITE, MONO) && output.Save(buffer) && output.Close();
}

int WavFile::Save(Sample &data)
{
#ifdef USE_LIBSNDFILE
	if (m_FileHandle==NULL || data.GetLength()==0)
	{
		return 0;
	}
	
	if (m_FileInfo.channels==1 && (m_FileInfo.format & SF_FORMAT_SUBMASK)==SF_FORMAT_PCM_16)
		sf_command(m_FileHandle, SFC_SET_CLIPPING, NULL, SF_TRUE);

	if (sf_writef_float(m_FileHandle, data.GetNonConstBuffer(), data.GetLength()) != data.GetLength())
	{
		cerr<<"WavFile: an error occured writing to the file"<<endl;
		return 0;
	}	

	m_FileInfo.frames += data.GetLength();
	return 1;
#else
	if (m_File == NULL || m_DataStart != WRITING || data.GetLength() <= 0)
		return 0;

	const uint64_t frames = data.GetLength();
	const uint64_t end = m_CurSeekPos + frames * (m_BitsPerSample / 8);
	if (!fits_wave(end))
		return 0;
	
	for (int n=0; n<data.GetLength(); n++)
	{
		float m=(float)data[n];
		if (m<-1) m=-1; if (m>1) m=1;

		switch (WavFile::m_BitsPerSample)
		{
			case 16:
				write_float_as_16bit_short(m, m_File);
			break;	

			case 24:
				write_float_as_24bit_int(m, m_File);
			break;	

			case 32:
				write_float_as_32bit_float(m, m_File);
			break;	

			default: return 0;
		}
	}
	
	if (m_File->Failed())
		return 0;
	m_CurSeekPos = static_cast<long>(end);
	return 1;
#endif
}

int WavFile::Save(short *data, int Bytes)
{
#ifdef USE_LIBSNDFILE
	if (m_FileHandle==NULL || data==NULL)
	{
		return 0;
	}
	
	sf_write_short(m_FileHandle, data, Bytes*m_FileInfo.channels/2);

	return 1;
#else
	if (m_File == NULL || m_DataStart != WRITING || data == NULL || Bytes < 0)
		return 0;

	if (!fits_wave(static_cast<uint64_t>(m_CurSeekPos) + Bytes))
		return 0;
	const size_t written = m_File->Write(data, Bytes);
	m_CurSeekPos += written;
	return written == static_cast<size_t>(Bytes);
#endif
}

int WavFile::Save(float *left, float *right, int Length)
{
#ifdef USE_LIBSNDFILE
	if (m_FileHandle==NULL || left==NULL || right==NULL)
	{
		return 0;
	}

	if (IsStereo())// Interleave the channels into buffer and write
	{
		float *TempBuf = new float[Length*2];
		for (int n=0; n<Length; n++)
		{
			TempBuf[(n*2)] = left[n];
			TempBuf[(n*2)+1] = right[n];
		}
 
		sf_write_float(m_FileHandle, TempBuf, Length*2);
		delete[] TempBuf;
	}
	else // mix the channels into a mono buffer and then write
	{
		float *TempBuf = new float[Length];
		for (int n=0; n<Length; n++)
		{
			TempBuf[n] = left[n];
			TempBuf[n] += right[n];

			TempBuf[n]/=2;
		}
 
		sf_write_float(m_FileHandle, TempBuf, Length);
		delete[] TempBuf;
	}

	m_FileInfo.frames += Length;
	return 1;
#else
	if (m_File == NULL || m_DataStart != WRITING ||
	    left == NULL || right == NULL || Length < 0)
		return 0;

	const uint64_t frames = Length;
	const uint64_t end = m_CurSeekPos + frames * 2 * (m_BitsPerSample / 8);
	if (!fits_wave(end))
		return 0;

	for (int n=0; n<Length; n++)
	{
		float l=(float)left[n],r=(float)right[n];
		if (l<-1) l=-1; if (l>1) l=1;
		if (r<-1) r=-1; if (r>1) r=1;

		switch (WavFile::m_BitsPerSample)
		{
			case 16:
				write_float_as_16bit_short(l, m_File);
				write_float_as_16bit_short(r, m_File);
			break;	

			case 24:
				write_float_as_24bit_int(l, m_File);
				write_float_as_24bit_int(r, m_File);
			break;	

			case 32:
				write_float_as_32bit_float(l, m_File);
				write_float_as_32bit_float(r, m_File);
			break;	

			default: return 0;
		}
	}
	
	if (m_File->Failed())
		return 0;
	m_CurSeekPos = static_cast<long>(end);
	return 1;
#endif
}

#ifndef USE_LIBSNDFILE
int WavFile::GetSize()
{	
	int Bps = m_Header.FmtBitsPerSample/8;
	if ((Bps<1) || (Bps>4))
	{
		cerr<<"WavFile Warning: FmtBitsPerSample="<<m_Header.FmtBitsPerSample<<" (can't cope, treating as 16)"<<endl;
		m_Header.FmtBitsPerSample=16;
		Bps=2;
	}
	
	const long bytes = m_DataStart == WRITING
	    ? m_CurSeekPos - WAV_HEADER_BYTES
	    : m_DataHeader.DataLengthBytes;
	return bytes / (IsStereo() ? Bps * 2 : Bps);
}
#endif

int WavFile::Load(Sample &data, int Start, int NumSamples)
{
#ifdef USE_LIBSNDFILE
	if (m_FileInfo.channels>1) // mix the channels into a mono buffer
	{
		#ifdef TRACE_OUT
		cerr<<"WavFile::Load - Channels = "<<m_FileInfo.channels<<
		" Mixing down to mono..."<<endl;
		#endif

		float *TempBuf = new float[NumSamples*m_FileInfo.channels];
		if (NumSamples*m_FileInfo.channels!= sf_read_float(m_FileHandle, TempBuf, NumSamples*m_FileInfo.channels))
		{
			cerr<<"WavFile: Read error"<<endl;
			delete[] TempBuf;
			return 0;
		}

		for (int n=0; n<NumSamples; n++)
		{
			float value=0;
			for (int i=0; i<m_FileInfo.channels; i++)
				value += TempBuf[(n*m_FileInfo.channels)+i];

			value/=m_FileInfo.channels;

			data.Set(Start+n,value);
		}

		delete[] TempBuf;
	}
	else // it's mono.
	{
	    	float *TempBuf = new float[NumSamples];
		if (NumSamples!= sf_read_float(m_FileHandle, TempBuf, NumSamples))
		{
			cerr<<"WavFile: Read error"<<endl;
			delete[] TempBuf;
			return 0;
		}
		
		for (int n=0; n<NumSamples; n++)
			data.Set(Start+n,TempBuf[n]);
		
		delete[] TempBuf;
	}
	
	m_CurSeekPos+=NumSamples;
	return 1;
#else
	if (NumSamples <= 0)
		return 0;

	// mix the channels into a mono buffer
	const int channels = std::max<int>(1, m_Header.FmtChannels);
	const int wanted = NumSamples * channels;
	const int64_t left = std::max<int64_t>(0, (int64_t)m_DataStart + m_DataHeader.DataLengthBytes - m_CurSeekPos);
	const size_t bytes = std::min<int64_t>(left, (int64_t)sizeof(short) * wanted);

	short *TempBuf = new short[wanted];
	const size_t read = m_File->Read(TempBuf, bytes);
	m_CurSeekPos += read;

	if (read != bytes)
		cerr << "WavFile: read " << read << " bytes, expected " << bytes << endl;

	// what the file is short of is silent
	std::fill(TempBuf + read / sizeof(short), TempBuf + wanted, 0);

	for (int n=0; n<NumSamples; n++)
	{
		long value=0;
		for (int i=0; i<channels; i++)
		{
			short s = TempBuf[(n*channels)+i];
			SWAPSHORT(s);
			value+=s;
		}
		value/=channels;

		data.Set(Start+n,value/32768.f);
	}

	delete[] TempBuf;

	return read == bytes;
#endif
}

int WavFile::Load(short *data)
{
#ifdef USE_LIBSNDFILE
	if (m_FileInfo.channels>1) // mix the channels into a mono buffer 
	{
		#ifdef TRACE_OUT		
		cerr<<"WavFile::Load - Channels = "<<m_FileInfo.channels<<
		" Mixing down to mono..."<<endl;
		#endif
		
		short *TempBuf = new short[GetSize()*m_FileInfo.channels];
		if (GetSize()*m_FileInfo.channels!= sf_read_short(m_FileHandle, TempBuf, GetSize()*m_FileInfo.channels))
		{
			cerr<<"WavFile: Read error"<<endl;
			return 0;
		}

		for (int n=0; n<GetSize(); n++)
		{
			float value=0;
			for (int i=0; i<m_FileInfo.channels; i++)
				value += TempBuf[(n*m_FileInfo.channels)+i];

			value/=m_FileInfo.channels;

			data[n] = (short)value/SHRT_MAX;
		}

		delete[] TempBuf;
	}
	else // we can read the data directly in, it's mono.
	{
		if (GetSize()!= sf_read_short(m_FileHandle, data, GetSize()))
		{
			cerr<<"WavFile: Read error"<<endl;
			return 0;
		}	
	}	

	return 0;
#else
	if (m_Header.FmtChannels>1) // mix the channels into a mono buffer 
	{
		#ifdef TRACE_OUT		
		cerr<<"WavFile::Load - Channels = "<<m_Header.FmtChannels<<
		" Mixing down to mono..."<<endl;
		#endif
		
		short *TempBuf = new short[m_DataHeader.DataLengthBytes];
		if (m_DataHeader.DataLengthBytes!=(int)m_File->Read(TempBuf,m_DataHeader.DataLengthBytes))
    	{
    	    cerr<<"WavFile: Read error"<<endl;
    		return 0; 
    	}
		
		for (int n=0; n<GetSize(); n++)
		{
			long value=0;
			for (int i=0; i<m_Header.FmtChannels; i++)
			{
				short s = TempBuf[(n*m_Header.FmtChannels)+i];
				SWAPSHORT(s);
				value+=s;
			}
			value/=m_Header.FmtChannels;
			
			data[n]=value;
		}
		
		m_DataHeader.DataLengthBytes /= m_Header.FmtChannels;
		m_Header.FmtChannels=1;
		
		delete[] TempBuf;
	}
	else // we can read the data directly in, it's mono.
	{
    	if (m_DataHeader.DataLengthBytes==
		(int)m_File->Read(data,m_DataHeader.DataLengthBytes))
    	{
#ifdef WORDS_BIGENDIAN
			short *TempBuf = (short*)data;
			for (int n=0; n < m_DataHeader.DataLengthBytes / 2; n++)
				SWAPSHORT(TempBuf[n]);
#endif
    	    return 1;
    	}
	
    	cerr<<"WavFile: Read error"<<endl;
    	return 0;
	}
	
	return 0;
#endif
}

int WavFile::SeekToChunk(int Pos)
{
#ifdef USE_LIBSNDFILE
	if (m_CurSeekPos==Pos) return 0;
	m_CurSeekPos=Pos;

	if (sf_seek(m_FileHandle, m_CurSeekPos, SEEK_SET)==-1)
	{
           cerr<<"WavFile::SeekToChunk: Seek error"<<endl;
           return 0;
	}

	return 1;
#else
	Pos *= 2 * m_Header.FmtChannels;
	if (m_CurSeekPos==m_DataStart+Pos) return 1;

	m_CurSeekPos=m_DataStart+Pos;

	#ifdef TRACE_OUT		
	cerr<<"Seeking to "<<m_DataStart+Pos<<" "<<m_CurSeekPos<<endl;
	#endif
	if (!m_File->Seek(m_DataStart+Pos))
	{
		cerr<<"WavFile::SeekToChunk: Seek error"<<endl;
	}

	return 1;
#endif
}

int WavFile::LoadChunk(int NumSamples, Sample &ldata, Sample &rdata)
{
#ifdef USE_LIBSNDFILE
	float *TempBuf = new float[NumSamples * m_FileInfo.channels];
	int ChunkSize = 0;
  	    
	ChunkSize = (int)sf_read_float(m_FileHandle, TempBuf, NumSamples*m_FileInfo.channels);
  	    
	if ((NumSamples*m_FileInfo.channels)!=ChunkSize)
	{
		cerr<<"WavFile: Only recieved "<<ChunkSize<<" of "<<NumSamples<<": Read chunk error"<<endl;
		delete[] TempBuf;
		return 0;
	} else {
		// Extract and scale samples to float range +/-1.0
		for (int n=0; n<NumSamples; n++)
		{
			ldata.Set(n,TempBuf[n*m_FileInfo.channels]);
  
			if (m_FileInfo.channels>1)
				rdata.Set(n,TempBuf[n*m_FileInfo.channels+1]);
		}
		m_CurSeekPos+=NumSamples;
	}

	delete[] TempBuf;

	return 1;
#else
	int c = m_Header.FmtChannels;
	int SizeBytes = NumSamples * 2 * c; // 2 bytes per sample per channel
	short *TempBuf = new short[NumSamples * c];

	if (SizeBytes!=(int)m_File->Read(TempBuf,SizeBytes))
	{
		cerr<<"WavFile: Read chunk error"<<endl;
		delete[] TempBuf;
		return 0;
	} else {
		m_CurSeekPos+=SizeBytes;

		for (int n=0; n<NumSamples*c; n++)
		{
			SWAPSHORT(TempBuf[n]);
		}

	// Extract and scale samples to float range +/-1.0
		if (m_Header.FmtChannels==1) {
			for (int n=0; n<NumSamples; n++)
			{
				ldata.Set(n,TempBuf[n]/32768.f);
				// rdata allocated and set to zero when stream opened
			}
		} else {
			for (int n=0; n<NumSamples; n++)
			{
			// Only copy first two channels
				ldata.Set(n,TempBuf[n*c]/32768.f);
				rdata.Set(n,TempBuf[n*c+1]/32768.f);
			}
		}
	}

	delete[] TempBuf;

	return 1;
#endif
}
