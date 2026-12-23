// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_ROUTED_AUDIO_CLIENT_H
#define SPIRALCORE_ROUTED_AUDIO_CLIENT_H
#include "AudioClient.h"
#include <vector>
namespace Spiral
{
namespace Core
{
// A client of a server that connects named ports between programs, as JACK does.
// The core and the devices use only this. The server's own library is then needed
// by the backend module that implements it, and by nothing else.
class RoutedAudioClient : public AudioClient
{
public:
	virtual ~RoutedAudioClient();

	// Clients with the same owner and destination put their ports on one connection.
	// With deferOpen it is made by BackendSessions::Service, and Attach fails until
	// SessionReady.
	virtual void SetPortGroup(const void *owner, const std::string &prefix, bool deferOpen = false,
		bool exactName = false) = 0;
	virtual bool HasPortGroup() const = 0;
	virtual bool ResizePortGroup(unsigned inputs, unsigned outputs) = 0;
	virtual bool WaitingForSession() const = 0;
	virtual bool SessionReady() const = 0;

	virtual void GetPortNames(std::vector<std::string> &inputs, std::vector<std::string> &outputs) = 0;
	virtual void ConnectInput(int id, const std::string &port) = 0;
	virtual void ConnectOutput(int id, const std::string &port) = 0;
	virtual void DisconnectInput(int id) = 0;
	virtual void DisconnectOutput(int id) = 0;
	virtual std::string GetInputConnection(int id) const = 0;
	virtual std::string GetOutputConnection(int id) const = 0;

	virtual void ForgetRoutes() = 0;

	// Lists a port's possible peers for an editor, after changing one if it is named.
	// BackendSessions::Service does the work, and TakeRoutes fetches the answer.
	virtual void RequestRoutes(int port, unsigned ticket, const std::string &peer = "", bool connect = false) = 0;
	virtual bool TakeRoutes(std::string &result) = 0;

	// While a patch is being replaced, a client can be left with its server for the new
	// patch's device to reclaim. dispose is given one that nobody has reclaimed.
	virtual bool Retain(const void *scope, const std::string &key, void (*dispose)(RoutedAudioClient *)) = 0;
	virtual RoutedAudioClient *Reclaim(const void *scope, const std::string &key) = 0;
};
}
}
#endif
