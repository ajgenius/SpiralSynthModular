// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SSM_CLIP_TEMPO_H
#define SSM_CLIP_TEMPO_H
#include <stdint.h>
#include <limits>

class ClipTempo
{
public:
	ClipTempo() : rate(0)
	{
		Reset();
	}

	void Reset()
	{
		remainder = 0;
		fraction = 0;
	}

	static bool Valid(double bpm)
	{
		return bpm >= 5 && bpm <= 900;
	}

	uint64_t Advance(double framesPerSecond, unsigned hostRate)
	{
		const double maximum = double(std::numeric_limits<int64_t>::max());
		if (!hostRate || !(framesPerSecond >= 0 && framesPerSecond < maximum))
			return 0;

		if (rate != hostRate)
		{
			if (rate)
			{
				const double scaled = (remainder + fraction) * hostRate / rate;
				remainder = static_cast<uint64_t>(scaled);
				fraction = scaled - remainder;
			}

			rate = hostRate;
		}

		const double increment = framesPerSecond + fraction;
		const uint64_t units = static_cast<uint64_t>(increment);
		fraction = increment - units;
		const uint64_t total = remainder + units;
		remainder = total % rate;

		return total / rate;
	}

private:
	unsigned rate;
	uint64_t remainder;
	double fraction;
};

#endif
