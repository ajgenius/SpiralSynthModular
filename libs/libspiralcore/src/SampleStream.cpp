// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include "SampleStream.h"
#include "RiffWav.h"

using namespace std;
using namespace Spiral::Core;
using namespace SSMCompat;

// In samples: at 44.1 kHz it reads a second and a half ahead.
static const int PIECE = 4096;
static const int AHEAD = 16;
static const int BEHIND = 3;
static const int SLOTS = 24;

class SampleStream::Item : public SampleRequest::Item
{
public:
	struct Piece
	{
		Piece() : Left(PIECE), Right(PIECE), File(0), Number(-1) {}

		Sample Left, Right;
		int File, Number;
	};

	Item() : m_Place(0), m_Middle(0), m_Backwards(false)
	{
		fill(m_Pieces,m_Pieces+SLOTS,(Piece*)NULL);
		fill(m_Held,m_Held+SLOTS,-1);
	}

	// Whichever thread is at a piece has taken it out of its slot, and puts
	// it back after.
	Atomic<Piece*> m_Slots[SLOTS];

	int m_Place; // under the lock

protected:
	virtual ~Item()
	{
		for (int n=0; n<SLOTS; n++) delete m_Pieces[n];
	}

	virtual void Look()
	{
		const int count=Pieces(), place=count ? m_Place%count : 0;
		if (place!=m_Middle) m_Backwards=(place-m_Middle+count)%count > count/2;
		m_Middle=place;
	}

	virtual void Open(const string &Filename)
	{
		SampleRequest::Item::Open(Filename);
		fill(m_Held,m_Held+SLOTS,-1);
		m_Middle=0;
		m_Backwards=false;
		if (m_Size<=0) m_IsOpen=false;
	}

	virtual bool Load()
	{
		int wanted[SLOTS], count=0;
		if (m_IsOpen)
		{
			// the most urgent first
			const int step=m_Backwards ? -1 : 1;
			Want(wanted,count,m_Middle);
			Want(wanted,count,m_Middle+step);
			Want(wanted,count,0);
			for (int n=2; n<=AHEAD; n++) Want(wanted,count,m_Middle+n*step);
			for (int n=1; n<=BEHIND; n++) Want(wanted,count,m_Middle-n*step);
			Want(wanted,count,-1);
			Want(wanted,count,-2);
		}

		for (int n=0; n<count; n++)
		{
			if (find(m_Held,m_Held+SLOTS,wanted[n])!=m_Held+SLOTS) continue;

			int slot=0;
			while (find(wanted,wanted+count,m_Held[slot])!=wanted+count) slot++;

			// If it's being read just now, come back for it.
			if (!m_Pieces[slot]) m_Pieces[slot]=new Piece;
			else if (!m_Slots[slot].exchange(NULL,Acquire)) return true;

			Fill(*m_Pieces[slot],wanted[n]);
			m_Held[slot]=wanted[n];
			m_Slots[slot].store(m_Pieces[slot],Release);
			Done();
			return true;
		}

		Done();
		return false;
	}

private:
	int Pieces() const { return m_IsOpen ? (m_Size+PIECE-1)/PIECE : 0; }

	// Past the end is the start again, as it is for the player.
	void Want(int *wanted, int &count, int number) const
	{
		const int pieces=Pieces();
		number=(number%pieces+pieces)%pieces;
		if (find(wanted,wanted+count,number)==wanted+count) wanted[count++]=number;
	}

	void Fill(Piece &piece, int number)
	{
		const int start=number*PIECE;
		m_File->SeekToChunk(start);
		const bool good=m_File->LoadChunk(min(PIECE,m_Size-start),piece.Left,piece.Right);
		if (!good) piece.Left.Zero();
		if (!good || !m_IsStereo) piece.Right.Zero();
		piece.File=m_Loading;
		piece.Number=number;
	}

	Piece *m_Pieces[SLOTS];
	int  m_Held[SLOTS], m_Middle;
	bool m_Backwards;
};

SampleStream::SampleStream() :
SampleRequest(new Item),
m_Place(0),
m_Slot(0)
{
}

SampleStream::Item *SampleStream::Stream() const
{
	return static_cast<Item*>(m_Item);
}

void SampleStream::Post()
{
	// a new file starts at its beginning
	if (m_Expected) m_Place=0;
	Stream()->m_Place=m_Place;
	SampleRequest::Post();
}

bool SampleStream::Read(int Start, int NumSamples, Sample &Left, Sample &Right)
{
	if (!IsOpen() || Start<0 || NumSamples<=0 || Start+NumSamples>GetSize()) return false;

	if (!m_Expected && m_Place!=Start/PIECE)
	{
		m_Place=Start/PIECE;
		m_Unsent=true;
	}
	Send();

	for (int done=0; done<NumSamples; )
	{
		const int number=(Start+done)/PIECE, from=(Start+done)%PIECE;
		const int count=min(PIECE-from,NumSamples-done);

		bool found=false;
		for (int n=0; n<SLOTS && !found; n++)
		{
			const int slot=(m_Slot+n)%SLOTS;
			Item::Piece *piece=Stream()->m_Slots[slot].exchange(NULL,Acquire);
			if (!piece) continue;

			found=piece->File==m_Current && piece->Number==number;
			if (found)
			{
				for (int i=0; i<count; i++)
				{
					Left.Set(done+i,piece->Left[from+i]);
					Right.Set(done+i,piece->Right[from+i]);
				}
				m_Slot=slot;
			}
			Stream()->m_Slots[slot].store(piece,Release);
		}

		if (!found) return false;
		done+=count;
	}
	return true;
}
