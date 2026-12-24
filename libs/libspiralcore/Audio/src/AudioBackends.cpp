// SPDX-License-Identifier: GPL-2.0-or-later
// The backend compiled into libspiralcore, registered with the same
// descriptor a module would export. The others are modules in Plugins/Audio.
#include "AudioBackend.h"

using namespace Spiral::Core;

namespace Spiral { namespace Core { void RegisterBuiltinAudioBackends(AudioBackendRegistry *registry); } }

void Spiral::Core::RegisterBuiltinAudioBackends(AudioBackendRegistry *registry)
{
	registry->Register(DummyBackend());
}
