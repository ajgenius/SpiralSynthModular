// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioBackend.h"
#include "PipeWireClient.h"
#include <config.h>
using namespace Spiral::Core;

static void *Create(void *)
{
	return static_cast<AudioClient *>(new PipeWireClient);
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
	static const BackendDescriptor descriptor = {"audio", "pipewire", Create, Destroy};
	return &descriptor;
}
