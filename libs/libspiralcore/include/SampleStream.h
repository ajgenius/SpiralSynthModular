// SPDX-License-Identifier: GPL-2.0-or-later
// SampleStream — a file played straight from the disk. The loading thread keeps
// the part around the place it's being played in memory, and the start and the
// end, so going round or back to the beginning doesn't wait for it.
#ifndef SSM_SAMPLE_STREAM_H
#define SSM_SAMPLE_STREAM_H

#include "AsyncSampleLoader.h"

namespace Spiral
{
namespace Core
{

class SampleStream : public SampleRequest
{
public:
	SampleStream();

	// The samples from Start on, right only if it's stereo. False if they
	// aren't here yet; the loader is told where the reading has got to.
	bool Read(int Start, int NumSamples, Sample &Left, Sample &Right);

protected:
	virtual void Post();

private:
	class Item;
	Item *Stream() const;

	int m_Place, m_Slot;
};

}
}

#endif
