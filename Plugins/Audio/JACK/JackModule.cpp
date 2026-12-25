// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioBackend.h"
#include "JackClient.h"
#include <config.h>

using namespace Spiral::Core;

static void *CreateJack(void *) { return static_cast<AudioClient *>(new JackClient); }
static void DestroyJack(void *client) { delete static_cast<AudioClient *>(client); }
static const BackendSessions JackSessions = {
	JackClient::ServiceSessions, JackClient::BeginReplacement, JackClient::EndReplacement
};
static const BackendDescriptor JackBackend = {
	"audio", "jack", CreateJack, DestroyJack, &JackSessions
};

extern "C" const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}

extern "C" const BackendDescriptor *SpiralPlugin_GetAudioBackend() { return &JackBackend; }
