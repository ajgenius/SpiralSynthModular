// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SSM_VOICE_RANDOM_H
#define SSM_VOICE_RANDOM_H

#include <stdint.h>
#include <vector>

namespace Spiral
{
	class VoiceRandom
	{
	public:
		explicit VoiceRandom(uint32_t seed):
		    m_Seed(seed)
		{
		}

		void Resize(unsigned voices)
		{
			const unsigned previous = m_States.size();
			m_States.resize(voices);
			for (unsigned voice = previous; voice < voices; ++voice)
			{
				uint32_t seed = m_Seed + 0x9e3779b9u * (voice + 1);
				seed = (seed ^ (seed >> 16)) * 0x85ebca6bu;
				seed = (seed ^ (seed >> 13)) * 0xc2b2ae35u;
				seed ^= seed >> 16;
				m_States[voice] = seed ? seed : 1;
			}
		}

		int Next(unsigned voice)
		{
			uint32_t &state = m_States[voice];
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;

			return static_cast<int>(state >> 1);
		}

	private:
		uint32_t m_Seed;
		std::vector<uint32_t> m_States;
	};
}

#endif
