// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_NOTE_SNAP_MASK_H
#define SPIRAL_NOTE_SNAP_MASK_H

#include <algorithm>
#include <cmath>
#include <string>

namespace Spiral
{
	namespace NoteSnapMask
	{
		static const unsigned NamedMaskVersion = 2;
		static const unsigned KeyboardPitchVersion = 3;
		static const char *const Notes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

		struct PitchBoundaries
		{
			float Lower[129];

			PitchBoundaries(const float *notes, float maxFrequency)
			{
				const float scale = maxFrequency / 2;
				for (unsigned i = 0; i < 129; ++i)
				{
					const double hz = 440.0 * std::pow(2.0, (int(i) - 69) / 12.0);
					float cv = std::min(float(hz / scale - 1.0), float(hz) / scale - 1.0f);
					if (i < 128)
						cv = std::min(cv, notes[i] / scale - 1.0f);
					Lower[i] = (cv + 1.0f) * scale;
				}
			}
		};

		inline const char *LegacyPitch(unsigned key)
		{
			return Notes[(key + 11) % 12];
		}

		inline void UpgradeKey(std::string &key)
		{
			if (key.empty() || key.size() > 2)
				return;

			std::string note(key);
			if (note[0] >= 'a' && note[0] <= 'g')
				note[0] -= 'a' - 'A';
			for (unsigned i = 0; i < 12; ++i)
			{
				if (note == Notes[i])
				{
					key = LegacyPitch(i);
					return;
				}
			}
		}

		inline void UpgradeControl(std::string &control)
		{
			if (control.compare(0, 6, "value-") == 0)
			{
				std::string key = control.substr(6);
				UpgradeKey(key);
				control = "value-" + key;
			}
		}
	}
}

#endif
