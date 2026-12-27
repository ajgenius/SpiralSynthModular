// SPDX-License-Identifier: GPL-2.0-or-later
#include "AudioBackend.h"
#include "JackClient.h"

using namespace Spiral::Core;

static void *CreateJack(void *) { return static_cast<AudioClient *>(new JackClient); }
static void DestroyJack(void *client) { delete static_cast<AudioClient *>(client); }
static const BackendSessions JackSessions = {
	JackClient::ServiceSessions, JackClient::BeginReplacement, JackClient::EndReplacement
};
static const BackendDescriptor JackBackend = {
	SPIRAL_AUDIO_PLUGIN_ABI, "audio", "jack", CreateJack, DestroyJack, &JackSessions
};

extern "C" const BackendDescriptor *SpiralPlugin_GetAudioBackend() { return &JackBackend; }
