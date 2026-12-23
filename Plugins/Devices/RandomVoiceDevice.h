// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SSM_RANDOM_VOICE_DEVICE_H
#define SSM_RANDOM_VOICE_DEVICE_H

#include "Device.h"
#include "VoicePool.h"
#include "VoiceRandom.h"
#include <cstdlib>

namespace Spiral
{
	template <class Plugin>
	class RandomVoiceDevice : public Core::Device, public VoiceCopySource
	{
	public:
		virtual SpiralPlugin *CreateVoiceCopy() const
		{
			return new Plugin(m_Random);
		}

		virtual void SetVoice(SpiralPlugin *first, unsigned voice, unsigned voices)
		{
			m_Voice = voice;
			if (this == first)
				m_DeviceRandom.Resize(voices);
			else
				m_Random = static_cast<Plugin *>(first)->m_Random;
		}

	protected:
		explicit RandomVoiceDevice(VoiceRandom *shared)
			: m_DeviceRandom(shared ? 0 : std::rand()),
			  m_Random(shared ? shared : &m_DeviceRandom),
			  m_Voice(0)
		{
			if (!shared)
				m_DeviceRandom.Resize(1);
		}

		int NextRandom()
		{
			return m_Random->Next(m_Voice);
		}

	private:
		VoiceRandom m_DeviceRandom;
		VoiceRandom *m_Random;
		unsigned m_Voice;
	};
}

#endif
