/*  SpiralSound
 *  Copyleft (C) 2001 David Griffiths <dave@pawfal.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/ 

#include "AudioDriver.h"
#include "DeviceClassRegistry.h"
#include "RoutedAudioClient.h"
#include "AudioStream.h"
using Spiral::Core::RoutedAudioClient;

using namespace std;

#ifndef JackPLUGIN
#define JackPLUGIN

const int MAX_PORTS = 64;
const int MIN_PORTS = 2;

class JackPlugin : public AudioDriver, public StablePortLayout
{
public:
	static const Spiral::Core::DeviceClass &Class();
	static void SetCreationDefaults(int sends, int returns, bool attach);
	JackPlugin();
	virtual ~JackPlugin();

	virtual PluginInfo& Initialise(const HostInfo *Host);
	
	/* General Plugin Function */
	virtual void	Execute();
	virtual void	ExecuteCommands();

	virtual bool	Kill();
	virtual void	Reset();
	
	/* Audio Driver Specific Functions */
	virtual bool			IsAudioDriver() { return true; }
	virtual AudioProcessType	ProcessType() { return AudioDriver::ALWAYS; }		
	virtual void			ProcessAudio();
	virtual void ServiceAudio();

	/* Jack Plugin Specific Functions */
	int GetInputCount() const { return m_InputCount; }

	int GetOutputCount() const { return m_OutputCount; }
	unsigned GetDrift() const { return m_Stream.Errors(); }
	// Native callback position and the monotonic graph capture position.
	unsigned long GetClientFrame() { Spiral::Core::AudioCycleTiming timing; return m_Stream.Timing(timing) ? timing.Frame : 0; }
	unsigned long GetCaptureFrame() const { return m_CaptureFrame; }

	// NULL when the JACK backend could not be loaded.
	RoutedAudioClient *GetJackClient()    { return m_JackClient; }
	bool IsAttached() const { return m_JackClient && m_JackClient->IsAttached(); }

        void SetNumberPorts (int nInputs, int nOutputs);

	enum GUICommands{NONE,UPDATE_NAMES,
		CHECK_PORT_CHANGES,ATTACH,DETACH,CONNECT_INPUT,CONNECT_OUTPUT,DISCONNECT_INPUT,DISCONNECT_OUTPUT,
		LIST_ROUTES,
		ADD_ROUTE,
		REMOVE_ROUTE
	};

	struct GUIArgs
	{
		int PortIndex;
		int RouteTicket;

		char Port[256];
	};

	void Attach();
	void Detach();

	/* Jack Plugin Streaming - soon to be obsolete and for backward compatibility only*/
	virtual void	Describe(Spiral::Core::Description &d);
	virtual void	Apply(Spiral::Core::Description::Reader &r);			
private:
	GUIArgs m_GUIArgs;	

	Spiral::Core::SignedProperty m_NumInputs, m_NumOutputs, m_Group;
	Spiral::Core::StringProperty m_LegacyClient;
	std::string EndpointKey() const;
	void ClaimGroup(long desired);
	void OpenClient(bool deferOpen);
	void CloseClient();
	void ForgetRoutes();
	Spiral::Core::ToggleProperty m_Attached, m_Requested;
	double m_NextAttach;
	
	int m_Version;
	
	// slightly clumsy, but we have to share this data with the gui
	Spiral::Core::SignedProperty m_NumInputPortNames;
	char m_InputPortNames[MAX_PORTS][256];
	Spiral::Core::SignedProperty m_NumOutputPortNames;
	char m_OutputPortNames[MAX_PORTS][256];
	char m_InputConnections[MAX_PORTS][256];
	char m_OutputConnections[MAX_PORTS][256];
	void RefreshConnectionEcho();

	void GetPortNames(std::vector<std::string> &InputNames, std::vector<std::string> &OutputNames)
	{
		if (m_JackClient) m_JackClient->GetPortNames(InputNames, OutputNames);
	}

	void ConnectInput(int n, const std::string &JackPort)  { if (m_JackClient) m_JackClient->ConnectInput(n,JackPort); }
	void ConnectOutput(int n, const std::string &JackPort)
	{ if (m_JackClient) m_JackClient->ConnectOutput(n, JackPort);
	}
	void DisconnectInput(int n)  { if (m_JackClient) m_JackClient->DisconnectInput(n); }
	void DisconnectOutput(int n) { if (m_JackClient) m_JackClient->DisconnectOutput(n); }

        void CreatePorts (int nInputs, int nOutputs, bool );

	bool		m_UpdateNames;
	Spiral::Core::ToggleProperty m_Connected;	
	RoutedAudioClient *m_JackClient;
	RoutedAudioClient::RouteList m_UnusedRoutes; // cables to save again when JACK could not be loaded
	int		m_JackInstanceID;
	
	//clunky work-around for unique ID
	static int JackInstanceCount;
	Spiral::Core::AudioStream m_Stream;
	std::vector<float> m_EnginePeriod;
	unsigned m_RingFrames;
	unsigned m_NativeRate;
	unsigned long m_CaptureFrame;
	void BuildRings();
	void DropRings();
	int m_InputCount;

	int m_OutputCount;
};

#endif
