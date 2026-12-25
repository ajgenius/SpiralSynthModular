// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioBackend.h"
#include "AlsaClient.h"
#include <config.h>
using namespace Spiral::Core;

static void *Create(void *)
{
	return static_cast<AudioClient *>(new AlsaClient);
}

static void Destroy(void *client)
{
	delete static_cast<AudioClient *>(client);
}

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

extern "C" const BackendDescriptor *SpiralPlugin_GetAudioBackend()
{
	static const BackendDescriptor descriptor = {"audio", "alsa", Create, Destroy};
	return &descriptor;
}
