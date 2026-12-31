/*  SpiralSynthModular
 *  Copyleft (C) 2002 David Griffiths <dave@pawfal.org>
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

#include <limits>
#include <climits>
#include <sstream>
#include "SpumoniOwner.h"
#include "File.h"
#include "Folder.h"
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#endif
#include <string>
#include <iostream>
#include <sstream>
#include <set>
#include <cctype>
#include <algorithm>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <cerrno>
#include <string.h>
#include <FL/Fl.H>
#include <FL/Enumerations.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Tooltip.H>
#include "EventMapImport.h"
#include "SpiralSynthModular.h"
#include "libs/libspiralcore/Devices/DiskWriter/DiskWriterPlugin.h"
#include "AudioTransportHub.h"
#ifdef HAVE_JACK_CLIENT
#include "libs/libspiralcore/Devices/Jack/JackPlugin.h"
#endif
#include "AudioBackend.h"
#include "MidiBackend.h"
#include "ApplicationPaths.h"
#include "Midi.h"
#include "DeviceClassRegistry.h"
#include "PanelRegistry.h"
#include "PanelWindow.h"
#include "libs/libSpiralPanels/include/Panel.h"
#include "PanelControl.h"
#include "PanelProperty.h"
#include "libs/libSpiralPanels/include/Controls.h"
#include "DeviceSource.h"
#include "FltkView.h"
#include "OutputPlugin.h"
#include "EventInputPlugin.h"
#include "SubPatchDevice.h"
#ifdef HAVE_LADSPA
#include "LADSPAPlugin.h"
#endif
#include "PatchProject.h"
#include "PatchFile.h"
#include <FL/fl_ask.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Window.H>
#include "UnavailablePlugin.h"
#include "SpiralInfo.h"
#include "SpiralPluginGUI.h"
#include "JSON.h"
#include "PositionalReader.h"
#include <iterator>
#include <iomanip>
#include <climits>
#include "GUI/SSM.xpm"
#include "GUI/SpiralIcon.xpm"
#include "GUI/load.xpm"
#include "GUI/save.xpm"
#include "GUI/new.xpm"
#include "GUI/options.xpm"
#include "GUI/comment.xpm"
#include "PawfalYesNo.h"

//#define DEBUG_PLUGINS
//#define DEBUG_STREAM

const static string LABEL = "SpiralSynthModular "+VER_STRING;
static string TITLEBAR;

static const int FILE_VERSION = 4;

static Spiral::Core::PositionalReader *ContractReader()
{
	static bool tried = false;
	static Spumoni::Owner<Spumoni::JSON>::Ptr contract;
	static Spumoni::Owner<Spiral::Core::PositionalReader>::Ptr reader;

	if (!tried)
	{
		tried = true;
		const Spiral::Core::SearchPaths schemas =
			Spiral::Core::ApplicationPaths::Get()->For(Spiral::Core::ApplicationPaths::Schemas);
		const string path = schemas.GetFullPath("SpiralPositionalText.json");
		string error = "not found";

		if (!path.empty())
			contract.reset(Spumoni::ParseJSON(path.c_str(), &error));

		if (contract.get())
			reader.reset(new Spiral::Core::PositionalReader(*contract));
		else
		{
			cerr << "SpiralSynthModular: no file contract: " << error << " in";
			for (size_t n = 0; n < schemas.Paths().size(); ++n)
				cerr << " " << schemas.Paths()[n];
			cerr << endl;
		}
	}

	return reader.get();
}

static int LoadAs(int PluginID)
{
	Spiral::Core::PositionalReader *reader = ContractReader();

	return reader ? (int)reader->LoadAs(PluginID) : PluginID;
}

static bool LegacySamplerFiles(const Spiral::Core::PositionalReader &reader, const string &dir)
{
	if (!reader.Complete())
		return false;

	typedef Spiral::Core::PositionalReader::Device Device;
	const vector<Device> &devices = reader.Devices();
	bool sampler = false;

	for (size_t i = 0; i < devices.size(); ++i)
	{
		if (devices[i].id == 32 && reader.LoadAs(devices[i].pluginID) == 32)
			return false;

		if (devices[i].pluginID == 32)
			sampler = true;
	}

	if (!sampler)
		return false;

	DIR *files = opendir(dir.c_str());
	if (!files)
		return false;

	const string prefix = "PoshSampler";
	bool found = false;
	for (;;)
	{
		errno = 0;
		const dirent *entry = readdir(files);
		if (!entry)
		{
			if (errno)
				found = false;
			break;
		}
		const string name = entry->d_name;

		if (name.compare(0, prefix.size(), prefix))
			continue;

		const size_t end = name.find_first_not_of("0123456789", prefix.size());
		if (end == string::npos || end == prefix.size() || name.size() != end + 6 ||
		    name[end] != '_' || name[end + 1] < '0' || name[end + 1] > '7' ||
		    name.compare(end + 2, 4, ".wav"))
			continue;

		found = name.compare(0, end, "PoshSampler32") == 0;
		if (!found)
			break;
	}

	closedir(files);
	return found;
}

// The device line of a patch: the device's state, as the contract finds it
// the state. False when the state cannot be told apart from what follows
// it, which ends the load: nothing after it can be placed.
static bool ReadDeviceState(iostream &s, const string &text, int PluginID, Spiral::Core::Description &state,
                            std::vector<long> &outputPorts)
{
	Spiral::Core::PositionalReader *reader = ContractReader();

	if (reader)
	{
		size_t at = s.tellg(), consumed = 0;
		string error;
		if (reader->ReadState(PluginID, text, at, state, consumed, error, outputPorts))
		{
			s.seekg(at + consumed);
			return !s.fail();
		}

		char id[32];
		snprintf(id, sizeof(id), "%d", PluginID);
		SpiralInfo::Alert("Plugin "+string(id)+" state is not under the file contract ("+error+") - aborting load");

		return false;
	}

	SpiralInfo::Alert("No file contract - cannot load a patch");

	return false;
}

static std::string JSONDocument(std::istream &s)
{
	std::streampos here = s.tellg();
	int c = s.peek();

	while (c == ' ' || c == '\t' || c == '\r' || c == '\n')
	{
		s.get();
		c = s.peek();
	}

	if (c != '{')
	{
		s.clear();
		s.seekg(here);

		return "";
	}

	std::string text((std::istreambuf_iterator<char>(s)), std::istreambuf_iterator<char>());

	return text;
}

static bool HostIO(int plugin)
{
	return plugin == 0 || plugin == 2 || plugin == 31 || plugin == 40;
}

static bool RootOnlyDevice(int plugin)
{
	return HostIO(plugin) || plugin == 18 || plugin == Spiral::Core::EventMapImport::Sequencer;
}

static bool RootOnlyDevice(const Spiral::Core::DeviceDescription &device)
{
	if (device.IsSubPatch())
		return false;

	const long id = device.HasValue("id") ? std::strtol(device.Value("id").c_str(), NULL, 10) : -1;
	if (id >= 0 && id < 4096)
		return RootOnlyDevice((int)id);

	const string key = device.Value("key");
	if (!key.empty())
		return key == "OutputPlugin" || key == "MidiPlugin" || key == "MatrixPlugin"
			|| key == "JackPlugin" || key == "KeyboardPlugin" || key == "SequencerPlugin";
	const string name = device.Value("name");

	return id < 0 && (name == "Output" || name == "Midi" || name == "MIDI" || name == "Matrix"
		|| name == "Jack" || name == "Keyboard" || name == "Sequencer");
}

static int Numbers[512];

static const int MAIN_WIDTH     = 700;
static const int MAIN_HEIGHT    = 600;
static const double AlertSeconds = 5;
static const int StatusWidth    = 150; // at the right of the breadcrumb's row
static const int SLIDER_WIDTH   = 15;
static const int ICON_DEPTH     = 3;
static const int COMMENT_ID     = -1;

using namespace std;

map<int,DeviceWin*> SynthModular::m_DeviceWinMap;
bool SynthModular::m_CallbackUpdateMode = false;

//////////////////////////////////////////////////////////

DeviceWin::~DeviceWin()
{
}

//////////////////////////////////////////////////////////

SynthModular::SynthModular(bool offline):
m_ResetingAudioThread(false),
m_DriverFrames(0),
m_DriverRate(0),
m_Offline(offline),
m_Frozen(offline),
m_NextID(0),
m_RunVoices(false),
m_VoiceTopology(0),
m_MainMenu(NULL),
m_SysMenu(NULL),
m_WantChrome(false),
m_Topbar(NULL),
m_Canvas(NULL),
m_CanvasScroll(NULL),
m_Drawer(NULL),
m_Status(NULL),
m_Breadcrumb(NULL),
m_TopWindow(NULL),
m_PatchVoices(0),
m_VoicesStale(false),
m_SavePointCount(0),
m_BranchDocument(false),
m_MenuStateKnown(false),
m_MenuSelection(false),
m_MenuPaste(false),
m_MenuSavePoints(false),
m_MenuPackage(false),
m_MidiLearn(NULL),
m_MidiLearnData(NULL),
m_MidiPage(NULL),
m_BindPage(-1),
m_PickDevice(-1),
m_PickOpened(false)
{
	pthread_mutexattr_t recursive;

	pthread_mutexattr_init(&recursive);
	pthread_mutexattr_settype(&recursive, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&m_CycleLock, &recursive);
	pthread_mutexattr_destroy(&recursive);
	/* Shared Audio State Information  */
	ApplyEngineSettings();
	m_Info.BUFSIZE = m_SavedFrames;
	m_Info.SAMPLERATE = m_SavedRate;
	m_Info.PAUSED = false;
	m_Info.FRAME = 0;
	m_Info.ROLLING = true;

	/* obsolete - REMOVE SOON  */
	m_Info.FRAGSIZE = SpiralInfo::FRAGSIZE;
	m_Info.FRAGCOUNT = SpiralInfo::FRAGCOUNT;
	m_Info.OUTPUTFILE = SpiralInfo::OUTPUTFILE;
	m_Info.AUDIOCLIENT = SpiralInfo::AUDIOCLIENT;
	m_Info.MIDIFILE = SpiralInfo::MIDIFILE;
	m_Info.POLY = SpiralInfo::POLY;

	/* Shared GUI Preferences Information  */
	m_Info.GUI_COLOUR = SpiralInfo::GUI_COLOUR;
	m_Info.SCOPE_BG_COLOUR = SpiralInfo::SCOPE_BG_COLOUR;
	m_Info.SCOPE_FG_COLOUR = SpiralInfo::SCOPE_FG_COLOUR;
	m_Info.SCOPE_SEL_COLOUR = SpiralInfo::SCOPE_SEL_COLOUR;
	m_Info.SCOPE_IND_COLOUR = SpiralInfo::SCOPE_IND_COLOUR;
	m_Info.SCOPE_MRK_COLOUR = SpiralInfo::SCOPE_MRK_COLOUR;
	m_Info.GUICOL_Device = SpiralInfo::GUICOL_Device;
	m_Info.GUIDEVICE_Box = SpiralInfo::GUIDEVICE_Box;

	for (int n=0; n<512; n++)
		Numbers[n]=n;

	m_CH.Register("Frozen",&m_Frozen);
	AudioTransportHub::Get()->SetDestinationDefaults(SpiralInfo::AUDIO_DESTINATIONS);
	AudioTransportHub::Get()->SetHost(&m_Info);
}

//////////////////////////////////////////////////////////

SynthModular::~SynthModular()
{
	// main has stopped the engine; no channel handshake can run now.
	m_Frozen = true;
	ClearUp(false);
	AudioTransportHub::Get()->SetHost(NULL);
	delete m_SettingsWindow;
	delete m_TopWindow;
	// Editors before devices, the reverse of loading.
	Spiral::Core::PanelRegistry::PackUpAndGoHome();
	Spiral::Core::DeviceClassRegistry::PackUpAndGoHome();
	Spiral::Core::MidiDevice::PackUpAndGoHome();
	// The MidiPlugin instances are gone with the devices, so the
	// backend they shared is too; its module can leave now.
	Spiral::Core::MidiBackendRegistry::PackUpAndGoHome();
	pthread_mutex_destroy(&m_CycleLock);
}

//////////////////////////////////////////////////////////

void SynthModular::StopAudioForExit()
{
	pthread_mutex_lock(&m_CycleLock);
	AudioTransportHub *hub = AudioTransportHub::Get();
	hub->Close();
	pthread_mutex_unlock(&m_CycleLock);
	FreezeAll();
}

void SynthModular::ClearUp(bool synchronize)
{
	if (synchronize)
		FreezeAll();

	ClearVoices();

	m_Canvas->Clear();

	for (map<int,DeviceWin*>::iterator i=m_DeviceWinMap.begin(); i!=m_DeviceWinMap.end(); i++)
	{
		//Stop processing of audio if any
		if (i->second->m_Device)
			i->second->m_Device->Kill();

		Fl_DeviceGUI *gui = i->second->m_DeviceGUI;
		if (gui)
		{
			gui->Clear();
			if (gui->GetPluginWindow())
				gui->GetPluginWindow()->hide();

			if (!synchronize)
				delete gui;
		}

		delete i->second->m_Device;
		i->second->m_Device=NULL;

		if (!synchronize)
			delete i->second;
	}

	// The next patch is placed at its saved window coordinates: from the
	// same view every time, not from wherever the last one left it.
	m_Canvas->ResetView();
	m_DeviceWinMap.clear();
	m_SampleProjects.clear();
	m_NextID=0;
	m_PatchVoices=0;

	if (synchronize)
		SetPatchVoices(0);

	StopMidiPick();
	m_MidiMap.Devices.clear();
	m_MidiLearn=NULL;

	if (m_MidiPage)
		m_MidiPage->Refresh();

	if (synchronize)
		ThawAll();
}

//////////////////////////////////////////////////////////
#ifdef __APPLE__
static void SetRenderPeriod(unsigned frames, unsigned rate)
{
	static __thread uint64_t lastPeriod;
	const uint64_t period = rate ? uint64_t(frames) * NSEC_PER_SEC / rate : 0;

	if (period == lastPeriod || pthread_main_np())
		return;

	if (!lastPeriod)
	{
		int policy;
		sched_param params;
		if (pthread_getschedparam(pthread_self(), &policy, &params) || policy != SCHED_OTHER)
			return;
	}

	lastPeriod = period;
	const thread_t worker = pthread_mach_thread_np(pthread_self());
	if (period)
	{
		mach_timebase_info_data_t timebase;
		mach_timebase_info(&timebase);
		const double ticks = double(timebase.denom) / timebase.numer;

		thread_time_constraint_policy_data_t policy;
		policy.period = uint32_t(std::min(double(std::numeric_limits<uint32_t>::max()), period * ticks));
		policy.constraint = std::min(policy.period, uint32_t(10 * NSEC_PER_MSEC * ticks));
		policy.computation = policy.constraint / 2;
		policy.preemptible = TRUE;
		if (thread_policy_set(worker, THREAD_TIME_CONSTRAINT_POLICY,
			(thread_policy_t)&policy, THREAD_TIME_CONSTRAINT_POLICY_COUNT) == KERN_SUCCESS)
			return;
	}

	thread_extended_policy_data_t normal = { TRUE };
	thread_policy_set(worker, THREAD_EXTENDED_POLICY, (thread_policy_t)&normal, THREAD_EXTENDED_POLICY_COUNT);
}
#endif

// One engine period: wait for the transport to want the next block,
// run control work and the graph under the gate, hand the block over.
// This is the only thread that runs the graph; device callbacks and the
// blocking transport thread only move finished periods.
void SynthModular::Update()
{
	AudioTransportHub *hub=AudioTransportHub::Get();

	if (m_Frozen)
	{
		// Control owns the devices while frozen: only watch for the thaw.
		pthread_mutex_lock(&m_CycleLock);
		m_CH.UpdateDataNow(m_Info.FRAME);
		pthread_mutex_unlock(&m_CycleLock);
		if (!m_RenderWait.Until(AtomicClock::Platform().Now() + 0.001))
		usleep(1000);

		return;
	}

	pthread_mutex_lock(&m_CycleLock);
	m_CH.UpdateDataNow(m_Info.FRAME);

	if (m_Frozen)
	{
		pthread_mutex_unlock(&m_CycleLock);

		return;
	}

	RunRequests();
	hub->FollowExternalTransport(m_FollowTransport);
	m_DriverFrames = m_DriverRate = 0;
	if (Spiral::Core::MidiDevice *midi = Spiral::Core::MidiDevice::Get())
		midi->Collect();

	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); )
	{
		SpiralPlugin *plugin = i->second->m_Device;

		if (plugin && plugin->IsDead())
		{
			delete plugin;
			i->second->m_Device = NULL;
			m_DeviceWinMap.erase(i++);

			continue;
		}

		if (plugin && !m_ResetingAudioThread)
		{
			plugin->RunCommands();

			if (plugin->IsAudioDriver())
				static_cast<AudioDriver *>(plugin)->ServiceAudio();
		}

		++i;
	}

	int frames = m_SavedFrames;
	int rate = m_SavedRate;
	if (m_FollowFormat && m_DriverFrames > 0)
	{
		frames = m_DriverFrames;
		rate = m_DriverRate;
	}

	hub->EngineFormat(m_FollowFormat, frames, rate);
	if (frames != m_Info.BUFSIZE || rate != m_Info.SAMPLERATE)
	{
		m_Info.BUFSIZE = frames;
		m_Info.SAMPLERATE = rate;
		if (!m_ResetingAudioThread)
			ChangeAudioFormat();
		for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
			if (SubPatchDevice *box = m_Canvas->Box(i->first))
				box->ResizeBuffers();
	}

	const bool render = hub->PreparePeriod();
#ifdef __APPLE__
	SetRenderPeriod(hub->HasStreamClock() ? frames : 0, rate);
#endif

	if (render)
	{
		hub->BeginPeriod();
		m_Info.FRAME = hub->Frame();
		m_Info.ROLLING = hub->Rolling();
		RenderAudio();
		hub->CommitPeriod();
	}

	const double wake = hub->WakeTime();
	pthread_mutex_unlock(&m_CycleLock);

	if (!render && !m_RenderWait.Until(hub->Clock(), wake))
		usleep(1000);
}

void SynthModular::ChangeAudioFormat()
{
	for (map<int, DeviceWin *>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
	{
		SpiralPlugin *device = i->second->m_Device;
		if (!device || device->IsDead() || dynamic_cast<SubPatchDevice *>(device))
			continue;

		LiveAudioFormat::Apply(*device);
		map<int, VoicePool *>::iterator pool = m_VoicePools.find(i->first);
		if (pool != m_VoicePools.end())
			pool->second->ChangeAudioFormat(i->first, m_Info.BUFSIZE);
	}
}

void SynthModular::RenderAudio()
{
	m_RunVoices = m_Canvas->Topology() == m_VoiceTopology;

	if (!m_ResetingAudioThread)
	{
		for (
				map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin();
				i != m_DeviceWinMap.end();
				++i
			)
		{
			SpiralPlugin *plugin = i->second->m_Device;

			if (plugin && !plugin->IsDead() && plugin->IsAudioDriver())
			{
				AudioDriver *driver = static_cast<AudioDriver *>(plugin);

				if (driver->ProcessType() == AudioDriver::ALWAYS)
					driver->ProcessAudio();
			}
		}
	}

	// run the plugins (only ones connected to anything)
	const list<int> &ExecutionOrder = m_Canvas->ExecutionOrder();

	for (list<int>::const_reverse_iterator i=ExecutionOrder.rbegin(); i!=ExecutionOrder.rend(); i++)
		// use the graphsort order to remove internal latency
		RunDevice(*i);

	//we can safely turn this off here
	m_ResetingAudioThread = false;
}

void SynthModular::cb_RunDevice(int id, void *host)
{
	((SynthModular *)host)->RunDevice(id);
}

void SynthModular::RunDevice(int id)
{
	map<int,DeviceWin*>::iterator di=m_DeviceWinMap.find(id);

	if (di!=m_DeviceWinMap.end() && di->second->m_Device  && (! di->second->m_Device->IsDead())
	    && (!m_Info.PAUSED || m_ResetingAudioThread))
	{
		#ifdef DEBUG_PLUGINS
		cerr<<"Executing plugin "<<di->second->m_PluginID<<endl;
		#endif

		if (m_ResetingAudioThread)
		{
			di->second->m_Device->Reset();
		}
		else
		{
			di->second->m_Device->Execute();
			di->second->m_Device->GuardOutputs();
			di->second->m_Device->StampOutputs(m_Info.FRAME);
			di->second->m_Device->PublishFeeds();

			// If this is an audio device see if we need to ProcessAudio here
			if (di->second->m_Device->IsAudioDriver())
			{
				AudioDriver *driver = ((AudioDriver *)di->second->m_Device);

				if (driver->ProcessType() == AudioDriver::MANUAL)
				{
					driver->ProcessAudio();
				}
			}
		}

		map<int, VoicePool *>::iterator pool = m_VoicePools.find(id);

		if (pool != m_VoicePools.end())
			pool->second->Run(id, di->second->m_Device, m_RunVoices, m_ResetingAudioThread, m_Info.FRAME);

		#ifdef DEBUG_PLUGINS
		cerr<<"Finished executing"<<endl;
		#endif
	}
}

//////////////////////////////////////////////////////////

void SynthModular::Request(vector<int> &list, Fl_DeviceGUI *device)
{
	pthread_mutex_lock(&m_CycleLock);
	list.push_back(device->GetID());
	pthread_mutex_unlock(&m_CycleLock);

	map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(device->GetID());
	if (i != m_DeviceWinMap.end())
		i->second->m_AlertUntil = 0;
}

void SynthModular::cb_ClearDevice(Fl_Widget *o, void *v)
{
	SynthModular *synth = (SynthModular *)o->user_data();
	synth->Request(synth->m_ClearRequests, (Fl_DeviceGUI *)v);
}

void SynthModular::cb_ResetDevice(Fl_Widget *o, void *v)
{
	SynthModular *synth = (SynthModular *)o->user_data();
	synth->Request(synth->m_ResetRequests, (Fl_DeviceGUI *)v);
}

void SynthModular::RunRequests()
{
	if (m_ResetingAudioThread)
		return;

	for (size_t n = 0; n < m_ResetRequests.size(); ++n)
	{
		m_ResetingAudioThread = true;
		RunDevice(m_ResetRequests[n]);
		m_ResetingAudioThread = false;
	}

	for (size_t n = 0; n < m_ClearRequests.size(); ++n)
		for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
		{
			int page = i->first;
			while (page != m_ClearRequests[n] && page >= 0)
				page = m_Canvas->PageOf(page);
			if (page < 0 || !i->second->m_Device || i->second->m_Device->IsDead())
				continue;

			i->second->m_Device->ClearSound();
			map<int, VoicePool *>::iterator pool = m_VoicePools.find(i->first);
			if (pool != m_VoicePools.end())
				pool->second->ClearSound(i->first);
		}

	m_ResetRequests.clear();
	m_ClearRequests.clear();
}

void SynthModular::MendDevice(int id, DeviceWin *win)
{
	win->m_Device->Mend(&m_CycleLock);
	map<int, VoicePool *>::iterator pool = m_VoicePools.find(id);
	if (pool != m_VoicePools.end())
		pool->second->Mend(id, &m_CycleLock);
}

void SynthModular::MendDevices()
{
	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
		if (i->second->m_Device)
			MendDevice(i->first, i->second);
}

void SynthModular::WatchDevice(int id, DeviceWin *win)
{
	const double now = AtomicClock::Platform().Now();
	unsigned trips = win->m_Device->GuardTrips();
	map<int, VoicePool *>::iterator pool = m_VoicePools.find(id);
	if (pool != m_VoicePools.end())
		trips += pool->second->GuardTrips(id);

	if (trips > win->m_Trips)
		for (int page = id; page >= 0; page = m_Canvas->PageOf(page))
		{
			map<int,DeviceWin*>::iterator owner = m_DeviceWinMap.find(page);
			if (owner != m_DeviceWinMap.end())
				owner->second->m_AlertUntil = now + AlertSeconds;
		}

	win->m_Trips = trips;
	win->m_DeviceGUI->SetAlert(now < win->m_AlertUntil);
}

void SynthModular::RunHeldCommands()
{
	if (m_Frozen || m_ResetingAudioThread)
		return;

	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
	{
		SpiralPlugin *plugin = i->second->m_Device;

		if (plugin && !plugin->IsDead() && plugin->CommandHeld())
			plugin->GetChannelHandler()->Wait();
	}
}

void SynthModular::UpdatePluginGUIs()
{
	AudioTransportHub::ServiceConnections();
	ServiceMidiInput();

	if (m_Breadcrumb)
	{
		string root = m_FilePath;
		const size_t slash = root.find_last_of("/\\");
		if (slash != string::npos)
			root = root.substr(slash + 1);

		const size_t dot = root.find_last_of('.');
		if (dot != string::npos && dot > 0)
			root = root.substr(0, dot);

		m_Breadcrumb->SetRoot(root);
		m_Breadcrumb->Refresh();
	}

	RunHeldCommands();
	SyncSubPatches();

	if (m_VoicesStale || m_Canvas->Topology() != m_VoiceTopology)
		RebuildVoices();

	SyncVoices();

	// see if any need deleting
	for (map<int,DeviceWin*>::iterator i=m_DeviceWinMap.begin(); i!=m_DeviceWinMap.end(); )
	{
		if (i->second->m_DeviceGUI && i->second->m_DeviceGUI->GetPluginWindow())
		{
			SpiralGUIType *window = i->second->m_DeviceGUI->GetPluginWindow();
			if (SpiralPluginGUI *GUI = dynamic_cast<SpiralPluginGUI *>(window))
			{
				GUI->Update();
				i->second->m_DeviceGUI->OfferTitle(GUI->GetTitle());
				i->second->m_DeviceGUI->OfferIcon(GUI->GetIcon());
			}
		}

		if (Fl_DeviceGUI *view = i->second->m_DeviceGUI)
		{
			OptionalInputs *optional = dynamic_cast<OptionalInputs *>(i->second->m_Device);
			Spiral::Panels::PanelWindow *window = dynamic_cast<Spiral::Panels::PanelWindow *>(view->GetPluginWindow());
			Spiral::Panels::Panel *panel = window ? window->GetPanel() : NULL;

			for (int n = 0; (optional || panel) && n < view->GetInfo()->NumInputs; ++n)
			{
				bool offered = !optional || optional->InputOffered(n);
				if (panel)
					offered = panel->InputOffered(n, offered);

				if (!offered && view->InputWired(n) && !(panel && panel->OfferInput(n, true)) && optional)
					optional->OfferInput(n, true);
				view->OfferInput(n, offered || m_Canvas->InputBound(i->first, n));
			}
			view->FitSockets();

			if (HostedPlugin *hosted = dynamic_cast<HostedPlugin *>(i->second->m_Device))
				hosted->OutputsWired(view->OutputsWired());
		}

		if (i->second->m_DeviceGUI && i->second->m_Device && !i->second->m_DeviceGUI->Killed())
		{
			MendDevice(i->first, i->second);
			WatchDevice(i->first, i->second);
		}

		if (i->second->m_DeviceGUI && i->second->m_DeviceGUI->Killed())
		{
			bool erase = true;

			// Audio is walking this graph on another thread. Hold the same
			// gate RenderAudio uses, then drop it before destroying widgets.
			// ~SpiralPluginGUI calls Fl::check(), and Update() will erase this
			// map node as soon as the gate drops, so finish with the iterator first.
			pthread_mutex_lock(&m_CycleLock);

			//Stop processing of audio if any
			if (i->second->m_Device)
			{
				i->second->m_Device->Kill();
				erase = false;
			}

			//Clear GUI Device
			i->second->m_DeviceGUI->Clear();

			// Hide Device GUI FIRST
			if (i->second->m_DeviceGUI->GetPluginWindow())
			{
				i->second->m_DeviceGUI->GetPluginWindow()->hide();
			}

			if (m_Canvas->IsBox(i->first))
				ClearVoices();

			if (m_Canvas->IsBox(i->first))
				for (
						map<int,DeviceWin*>::iterator m = m_DeviceWinMap.begin();
						m != m_DeviceWinMap.end();
						++m
					)

					if (m->second->m_DeviceGUI && m_Canvas->PageOf(m->first) == i->first)
						Fl_DeviceGUI::Kill(m->second->m_DeviceGUI);

			if (SubPatchDevice *owner = m_Canvas->Box(m_Canvas->PageOf(i->first)))
			{
				std::ostringstream id;
				id << i->first;
				size_t before = owner->Panel.Bindings.size();
				owner->Panel.RemoveDevice(id.str());
				if (owner->Panel.Bindings.size() != before)
					owner->PanelChanged();
			}

			//Remove Device GUI from canvas
			m_Canvas->RemoveDevice(i->second->m_DeviceGUI);

			char listed[32];

			snprintf(listed, sizeof listed, "%d", i->first);

			if (m_PickDevice == i->first)
				StopMidiPick();

			if (m_MidiMap.Remove(listed) && m_MidiPage)
				m_MidiPage->Refresh();

			Fl_DeviceGUI *gui = i->second->m_DeviceGUI;
			i->second->m_DeviceGUI = NULL;

			if (erase)
				m_DeviceWinMap.erase(i++);
			else
				++i;

			pthread_mutex_unlock(&m_CycleLock);

			//Delete Device GUI - must delete here or sometimes plugin will randomly crash
			delete gui;

			continue;
		}

		i++;
	}

	m_Canvas->Poll();
	UpdateStatus();
}

void SynthModular::UpdateStatus()
{
	if (!m_Status) return;

	char text[64];
	const AtomicClock &clock = AudioTransportHub::Get()->Clock();
	if (clock.Rate() > 0)
		snprintf(text, sizeof(text), "Clock: %s, %.0f Hz", clock.Name(), clock.Rate());
	else
		snprintf(text, sizeof(text), "Clock: %s", clock.Name());

	if (!m_Status->label() || strcmp(text, m_Status->label()))
		m_Status->copy_label(text);
}

//////////////////////////////////////////////////////////

Spiral::Panels::PanelControl *SynthModular::MidiControl(const string &device, const string &control)
{
	char *end = NULL;
	const int id = (int)strtol(device.c_str(), &end, 10);
	map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(id);

	if (device.empty() || *end || i == m_DeviceWinMap.end() || !i->second->m_DeviceGUI || control.empty())
		return NULL;

	Spiral::Panels::PanelWindow *window =
		dynamic_cast<Spiral::Panels::PanelWindow *>(i->second->m_DeviceGUI->GetPluginWindow());
	Spiral::Panels::Panel *panel = window ? window->GetPanel() : NULL;

	return panel ? panel->FindControl(control) : NULL;
}

void SynthModular::LearnMidi(void (*learned)(int, int, void *), void *data)
{
	m_MidiLearn = learned;
	m_MidiLearnData = data;
}

namespace
{
	struct MidiPanelMove
	{
		enum { InputReset = -2, Superseded = -1 };
		Spiral::Core::MidiMap::Target Target;
		int Value;
	};

	void ResetMidiControls(SynthModular &synth)
	{
		const vector<Spiral::Core::MidiDeviceDescription> &devices = synth.MidiMap().Devices;
		for (size_t d = 0; d < devices.size(); ++d)
			for (size_t b = 0; b < devices[d].Bindings.size(); ++b)
				if (Spiral::Panels::PanelControl *control =
				    synth.MidiControl(devices[d].Device, devices[d].Bindings[b].Control))
					control->ResetDrive();
	}
}

void SynthModular::ServiceMidiInput()
{
	Spiral::Core::MidiDevice *midi = Spiral::Core::MidiDevice::Get();
	if (!midi)
		return;

	vector<MidiPanelMove> moves;
	vector<Spiral::Core::MidiMap::Target> targets;
	map<pair<string, string>, size_t> continuous;
	Spiral::Core::MidiPacket packet;
	int channel, controller, value;

	while (midi->ReadPatchInput(packet))
	{
#pragma push_macro("Status")
#undef Status
		if (packet.Status == 0xff)
#pragma pop_macro("Status")
		{
			MidiPanelMove reset = {Spiral::Core::MidiMap::Target(), MidiPanelMove::InputReset};
			moves.push_back(reset);
			continuous.clear();
			continue;
		}

		if (!Spiral::Core::ControlChange(packet, channel, controller, value))
			continue;

		if (m_MidiLearn)
		{
			void (*learned)(int, int, void *) = m_MidiLearn;
			m_MidiLearn = NULL;
			learned(channel, controller, m_MidiLearnData);

			continue;
		}

		targets.clear();
		m_MidiMap.Match(channel, controller, targets);
		for (size_t t = 0; t < targets.size(); ++t)
		{
			const Spiral::Core::MidiMap::Target &target = targets[t];
			Spiral::Panels::PanelControl *control = MidiControl(target.Device, target.Control);
			if (!control)
				continue;

			if (dynamic_cast<Fl_Button *>(Spiral::Panels::FltkView::WidgetOf(*control)))
			{
				continuous.clear();
			}
			else
			{
				const pair<string, string> key(target.Device, target.Control);
				map<pair<string, string>, size_t>::iterator previous = continuous.find(key);
				if (previous != continuous.end())
					moves[previous->second].Value = MidiPanelMove::Superseded;
				continuous[key] = moves.size();
			}

			MidiPanelMove move = {target, value};
			moves.push_back(move);
		}
	}

	for (size_t i = 0; i < moves.size(); ++i)
	{
		const MidiPanelMove &move = moves[i];
		if (move.Value == MidiPanelMove::InputReset)
			ResetMidiControls(*this);
		if (move.Value < 0)
			continue;

		if (Spiral::Panels::PanelControl *control = MidiControl(move.Target.Device, move.Target.Control))
			control->Drive(move.Value / 127.0);
	}
}

SpiralWindowType *SynthModular::CreateMainWindow()
{
	m_TopWindow = new SpiralWindowType(MAIN_WIDTH, MAIN_HEIGHT, LABEL.c_str());
	m_TopWindow->user_data((void*)(this));
	m_TopWindow->callback(cb_Close, this);
	//m_TopWindow->resizable(m_TopWindow);

	m_MainMenu = new Fl_Menu_Bar (0, 0, MAIN_WIDTH, 20, "");
	m_MainMenu->user_data((void*)(this));
	m_MainMenu->box(FL_PLASTIC_UP_BOX);
	m_MainMenu->textsize (10);
	m_TopWindow->add (m_MainMenu);

        // The macOS system menu bar always carries the menu; the strip inside
        // the window is a second copy of it, shown or not by the option. The
        // two keep their own items: FLTK inserts its own Window menu into the
        // system bar's array, so neither can be handed the other's.
#ifdef __APPLE__
	if (m_WantChrome)
	{
		m_SysMenu = new Fl_Sys_Menu_Bar (0, 0, MAIN_WIDTH, 1, "");
		m_SysMenu->user_data((void*)(this));
	}
#endif

	MenuAdd ("File/New", cb_New, (void*)(this), FL_MENU_DIVIDER);
	MenuAdd ("File/Load", cb_Load, (void*)(this), 0);
	MenuAdd ("File/Save", cb_Save, (void*)(this), 0);
	MenuAdd ("File/Save As", cb_SaveAs, (void*)(this), FL_MENU_DIVIDER);
	MenuAdd ("File/Merge", cb_Merge, (void*)(this), 0);
	MenuAdd ("File/Merge as Subpatch", cb_MergeAsSubPatch, (void*)(this), 0);
	MenuAdd ("File/Import as Branch", cb_ImportBranch, (void*)(this), FL_MENU_DIVIDER);
	MenuAdd ("File/Save Points", cb_SavePoints, (void*)(this), 0);
	MenuAdd ("File/Examples", cb_Examples, (void*)(this), FL_MENU_DIVIDER);
	MenuAdd ("File/Exit", cb_Close, (void*)(this), 0);
	MenuAdd ("Edit/Cut", cb_Cut, (void*)(this), 0);
	MenuAdd ("Edit/Copy", cb_Copy, (void*)(this), 0);
	MenuAdd ("Edit/Paste", cb_Paste, (void*)(this), 0);
	MenuAdd ("Edit/Paste as Subpatch", cb_PasteAsSubPatch, (void*)(this), 0);
	MenuAdd ("Edit/Delete", cb_Delete, (void*)(this), FL_MENU_DIVIDER);
        //MenuAdd ("Edit/Toolbars/Plugins", cb_Undefined, (void*)(this), 0);
        //MenuAdd ("Edit/Toolbars/Function", cb_Undefined, (void*)(this), 0);
        MenuAdd ("Edit/Options", cb_Options, (void*)(this), 0);
	MenuAdd ("View/Center Patch", cb_CenterPatch, (void*)(this), 0);
	MenuAdd ("View/MIDI Bindings", cb_MidiBindings, (void*)(this), 0);
        // Holds the Plugins menu's place in the order until the plugins load.
        MenuAdd ("Plugins/dummy", NULL, NULL, 0);
	MenuAdd ("Audio/Pause", cb_PlayPause, NULL, 0);
	MenuAdd ("Audio/Reset", cb_Reset, NULL, 0);
        //MenuAdd ("Help/Plugins/dummy", NULL, NULL, 0);
        //MenuAdd ("Help/Credits", NULL, (void*)(this), 0);
        // About lives where each platform expects it: the application menu
        // on macOS, which FLTK already provides and only needs a callback,
        // and a Help menu everywhere else.
#ifdef __APPLE__
	Fl_Sys_Menu_Bar::about (cb_About, (void*)(this));
#else
	MenuAdd ("Help/About", cb_About, (void*)(this), 0);
#endif

	int but = 50;
	int ToolbarHeight = but + 0;

	m_Topbar = new Fl_Pack (0, 20, MAIN_WIDTH, ToolbarHeight, "");
	m_Topbar->user_data((void*)(this));
	m_Topbar->type(FL_HORIZONTAL);
	m_Topbar->color(SpiralInfo::GUICOL_Button);
	m_TopWindow->add(m_Topbar);

	m_ToolbarPanel = new Fl_Pack (0, 20, but*6, ToolbarHeight, "");
	m_ToolbarPanel->user_data((void*)(this));
	m_ToolbarPanel->type(FL_VERTICAL);
	m_ToolbarPanel->color(SpiralInfo::GUICOL_Button);
	m_Topbar->add(m_ToolbarPanel);

	m_Toolbar = new Fl_Pack (0, 20, but*6, but, "");
	m_Toolbar->user_data((void*)(this));
	m_Toolbar->type(FL_HORIZONTAL);
	m_Toolbar->color(SpiralInfo::GUICOL_Button);
	m_ToolbarPanel->add(m_Toolbar);

	m_Load = new Fl_Button (0, 0, but, but, "");
	m_Load->user_data ((void*)(this));
	Fl_Pixmap *tPix = new Fl_Pixmap(load_xpm);
	m_Load->image(tPix->copy());
	delete tPix;
	m_Load->type(0);
	m_Load->box(FL_PLASTIC_UP_BOX);
	m_Load->color(SpiralInfo::GUICOL_Button);
	m_Load->selection_color(SpiralInfo::GUICOL_Tool);
	m_Load->labelsize (1);
	m_Load->tooltip("Load a patch file");
	m_Load->callback((Fl_Callback*)cb_Load);
	m_Toolbar->add(m_Load);

	m_Save = new Fl_Button(0, 0, but, but, "");
	m_Save->user_data ((void*)(this));
	tPix = new Fl_Pixmap(save_xpm);
	m_Save->image(tPix->copy());
	delete tPix;
	m_Save->type(0);
	m_Save->box(FL_PLASTIC_UP_BOX);
	m_Save->color(SpiralInfo::GUICOL_Button);
	m_Save->selection_color(SpiralInfo::GUICOL_Tool);
	m_Save->labelsize (1);
	m_Save->tooltip("Save a patch file");
	m_Save->callback((Fl_Callback*)cb_Save);
	m_Toolbar->add(m_Save);

	m_New = new Fl_Button(0, 0, but, but, "");
	m_New->user_data ((void*)(this));
	tPix = new Fl_Pixmap(new_xpm);
	m_New->image(tPix->copy());
	delete tPix;
	m_New->type(0);
	m_New->box(FL_PLASTIC_UP_BOX);
	m_New->color(SpiralInfo::GUICOL_Button);
	m_New->selection_color(SpiralInfo::GUICOL_Tool);
	m_New->labelsize (1);
	m_New->tooltip("New patch");
	m_New->callback((Fl_Callback*)cb_New);
	m_Toolbar->add(m_New);

	m_Options = new Fl_Button(0, 0, but, but, "");
	m_Options->user_data ((void*)(this));
	tPix = new Fl_Pixmap(options_xpm);
	m_Options->image(tPix->copy());
	delete tPix;
	m_Options->type(0);
	m_Options->box(FL_PLASTIC_UP_BOX);
	m_Options->color(SpiralInfo::GUICOL_Button);
	m_Options->selection_color(SpiralInfo::GUICOL_Tool);
	m_Options->labelsize (1);
	m_Options->tooltip("Options");
	m_Options->callback((Fl_Callback*)cb_Options);
	m_Toolbar->add(m_Options);

	m_NewComment = new Fl_Button(0, 0, but, but, "");
	tPix = new Fl_Pixmap(comment_xpm);
	m_NewComment->image(tPix->copy());
	delete tPix;
	m_NewComment->type(0);
	m_NewComment->box(FL_PLASTIC_UP_BOX);
	m_NewComment->color(SpiralInfo::GUICOL_Button);
	m_NewComment->selection_color(SpiralInfo::GUICOL_Tool);
	m_NewComment->labelsize (1);
	m_NewComment->tooltip("New comment");
	m_NewComment->callback((Fl_Callback*)cb_NewComment);
	m_Toolbar->add(m_NewComment);

	m_PlayResetGroup = new Fl_Pack (0, 0, but, but, "");
	m_PlayResetGroup->color(SpiralInfo::GUICOL_Button);
	m_Toolbar->add(m_PlayResetGroup);

	m_PlayPause = new Fl_Button(0, 0, but, but/2, "@||");
	m_PlayPause->user_data((void*)(this));
	m_PlayPause->type(0);
	m_PlayPause->box(FL_PLASTIC_UP_BOX);
	m_PlayPause->color(SpiralInfo::GUICOL_Button);
	m_PlayPause->selection_color(SpiralInfo::GUICOL_Tool);
	m_PlayPause->labelsize (10);
	m_PlayPause->tooltip("Pause");
	m_PlayPause->callback((Fl_Callback*)cb_PlayPause);
	m_PlayResetGroup->add(m_PlayPause);

	m_Reset = new Fl_Button(0, 0, but, but/2, "Reset");
	m_Reset->box(FL_PLASTIC_UP_BOX);
	m_Reset->color(SpiralInfo::GUICOL_Button);
	m_Reset->user_data((void*)(this));
	m_Reset->selection_color(SpiralInfo::GUICOL_Tool);
	m_Reset->labelsize (10);
	m_Reset->tooltip("Reset Audio State of all Plugins");
	m_Reset->callback((Fl_Callback*)cb_Reset);
	m_PlayResetGroup->add(m_Reset);

	m_GroupFiller = new Fl_Group (0, 0, 0, ToolbarHeight, "");
	m_GroupFiller->color(SpiralInfo::GUICOL_Button);
	m_Topbar->add (m_GroupFiller);

	m_GroupTab = new Fl_Tabs (0, 0, MAIN_WIDTH-m_GroupFiller->w()-but*6, ToolbarHeight, "");
	m_GroupTab->user_data ((void*)(this));
	m_GroupTab->box(FL_PLASTIC_DOWN_BOX);
	m_GroupTab->color(SpiralInfo::GUICOL_Button);
	m_GroupTab->selection_color(SpiralInfo::GUICOL_Button);
        m_GroupTab->callback((Fl_Callback*)cb_GroupTab);
	m_Topbar->add (m_GroupTab);

	// No resizable: the tab group is sized by LayoutChrome. With one set,
	// FLTK 1.3's Fl_Pack (plain Fl_Group::resize) scales every child on a
	// window resize before the layout runs, so the fixed buttons it then
	// measures have already grown and the tabs get what is left of that.
	// 1.4 leaves a pack's children alone and never showed it.
       	m_Topbar->resizable(NULL);

	/////////////////

	ToolbarHeight += 20; // Stretch this a bit to allow room for the menu-bar too.
	m_CanvasScroll = new Fl_Scroll (0, ToolbarHeight, MAIN_WIDTH, MAIN_HEIGHT-ToolbarHeight-Fl_Breadcrumb::Height(), "");
	m_TopWindow->add(m_CanvasScroll);
	m_TopWindow->resizable(m_CanvasScroll);

	m_Canvas = new Fl_Canvas(-5000, -5000, 10000, 10000, "");
	m_Canvas->SetGraphLock(&m_CycleLock);
	m_PatchPool.SetLookup(cb_FindDevice, this);
	m_Canvas->type(1);
	m_Canvas->box(FL_FLAT_BOX);
	m_Canvas->labeltype(FL_ENGRAVED_LABEL);
	m_Canvas->align(FL_ALIGN_TOP_LEFT|FL_ALIGN_INSIDE);
	m_Canvas->color(SpiralInfo::GUICOL_Canvas);
	m_Canvas->user_data((void*)(this));
	m_Canvas->SetConnectionCallback((Fl_Callback*)cb_Connection);
	m_Canvas->SetUnconnectCallback((Fl_Callback*)cb_Unconnect);
	m_Canvas->SetAddDeviceCallback((Fl_Callback*)cb_NewDeviceFromCanvasMenu);
	m_Canvas->SetCutDeviceGroupCallback((Fl_Callback*)cb_Cut);
	m_Canvas->SetCopyDeviceGroupCallback((Fl_Callback*)cb_Copy);
	m_Canvas->SetPasteDeviceGroupCallback((Fl_Callback*)cb_Paste);
	m_Canvas->SetPasteAsSubPatchCallback((Fl_Callback*)cb_PasteAsSubPatch);
	m_Canvas->SetMergePatchCallback((Fl_Callback*)cb_Merge);
	m_Canvas->SetAboutPatchCallback((Fl_Callback*)cb_AboutPatch);
	m_Canvas->SetAboutDeviceCallback((Fl_Callback*)cb_AboutDevice);
	m_Canvas->SetGroupCallback((Fl_Callback*)cb_Group);
	m_Canvas->SetUngroupCallback((Fl_Callback*)cb_Ungroup);
	m_Canvas->SetResetDeviceCallback((Fl_Callback*)cb_ResetDevice);
	m_Canvas->SetClearDeviceCallback((Fl_Callback*)cb_ClearDevice);
	m_Canvas->SetPageCallback((Fl_Callback*)cb_PageShown);
	m_Canvas->SetDropFileCallback((Fl_Callback*)cb_DropFile);

	m_CanvasScroll->add(m_Canvas);

	m_Breadcrumb = new Fl_Breadcrumb (0, MAIN_HEIGHT - Fl_Breadcrumb::Height(), MAIN_WIDTH, Fl_Breadcrumb::Height());
	m_Breadcrumb->color(SpiralInfo::GUICOL_Tool);
	m_Breadcrumb->Bind(m_Canvas);
	m_TopWindow->add(m_Breadcrumb);

	// The drawer starts as a rail at the canvas's right edge; drag the
	// bar or ask for About Patch to open it. Always bound: a patch that
	// is not a project yet still has a document to fill in, and saving
	// as a project is what keeps it.
	m_Drawer = new Fl_BoundaryDrawer (MAIN_WIDTH, ToolbarHeight, 1, MAIN_HEIGHT-ToolbarHeight);
	m_Drawer->color(SpiralInfo::GUICOL_Tool);
	m_Drawer->selection_color(SpiralInfo::GUICOL_Button);
	m_Drawer->CollapseChanged = cb_DrawerCollapse;
	m_Drawer->AddEvents = cb_AddEvents;
	m_Drawer->AddEventsData = this;
	m_Drawer->PatchVoicesChanged = cb_PatchVoices;
	m_Drawer->PatchVoicesChangedData = this;
	m_Drawer->CollapseChangedData = this;
	m_Drawer->Bind(&m_Document);
	m_Drawer->BindPorts(m_Canvas);
	m_TopWindow->add(m_Drawer);

	m_Status = new Fl_Box (MAIN_WIDTH - StatusWidth, MAIN_HEIGHT- Fl_Breadcrumb::Height(),
	                       StatusWidth, Fl_Breadcrumb::Height());
	m_Status->box(FL_FLAT_BOX);
	m_Status->color(SpiralInfo::GUICOL_Tool);
	m_Status->labelsize(10);
	m_Status->align(FL_ALIGN_RIGHT|FL_ALIGN_INSIDE);
	m_TopWindow->add(m_Status);
	m_MidiPage = new Fl_MidiBindings (0, 0, 1, 1);
	m_MidiPage->color(SpiralInfo::GUICOL_Tool);
	m_MidiPage->DeviceName = cb_MidiDeviceName;
	m_MidiPage->PickDevice = cb_PickMidiDevice;
	m_MidiPage->PickControl = cb_PickMidiControl;
	m_MidiPage->Learn = cb_LearnMidi;
	m_MidiPage->SourcePicked = cb_MidiSource;
	m_MidiPage->Data = this;
	m_MidiPage->Bind(&m_MidiMap);
	m_Drawer->BindMidi(m_MidiPage);
	m_Drawer->PickBinding = BeginControlBinding;
	m_Drawer->PickBindingData = this;
	m_Drawer->PreviewBinding = PreviewBoundControl;
	m_Drawer->BindingWidget = BoundWidget;

	m_SettingsWindow = new SettingsWindow;
	m_SettingsWindow->RegisterApp(this);

	// Re-run the layout whenever the window is resized, so the chrome keeps
	// up with its width instead of staying as wide as it opened.
	m_TopWindow->Relayout = cb_Relayout;
	m_TopWindow->RelayoutData = this;

	ApplyViewOptions();

	return m_TopWindow;
}

//////////////////////////////////////////////////////////

// A preference list names modules the way the preferences file always
// has: by file name, with or without the _DSP/_GUI split.
static bool ListedModule(const string &module)
{
	string stem = module.substr(module.rfind('/') + 1);
	stem = stem.substr(0, stem.find('.'));
	string::size_type split = stem.rfind('_');

	if (split != string::npos)
		stem.erase(split);

	for (
			vector<string>::const_iterator i = SpiralInfo::PLUGINVEC.begin();
			i != SpiralInfo::PLUGINVEC.end();
			++i
		)
		if (i->compare(0, stem.size(), stem) == 0)
			return true;

	return false;
}

void SynthModular::LoadPlugins (string pluginPath) {
     const int TabStrip = 14;
     int Width  = 36;
     int Height = m_GroupTab->h() - TabStrip;
     int SWidth  = 256;
     int SHeight = 256;
     Fl_Pixmap pic (SSM_xpm);
     Fl_Double_Window* Splash = NULL;
     Fl_Box *splashtext = NULL;

     if (m_WantChrome)
     {
     Splash = new Fl_Double_Window ((Fl::w()/2) - (SWidth/2), (Fl::h()/2) - (SHeight/2),
                                                       SWidth, SHeight, "SSM");
     Splash->border(0);
     Fl_Box* pbut = new Fl_Box (0, 8, SWidth, SHeight, "");
     pbut->box (FL_NO_BOX);
     pic.label (pbut);
     splashtext = new Fl_Box (5, SHeight-20, 200, 20, "Loading...");
     splashtext->labelsize (10);
     splashtext->box (FL_NO_BOX);
     splashtext->align (FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
     // The artwork used to carry the version, and said 0.2.3 CVS for twenty
     // years. Drawing it from the build is one place to be wrong instead of
     // two, and the one place keeps itself right.
     Fl_Box *splashversion = new Fl_Box (SWidth-115, SHeight-22, 110, 20, VERSION " GIT");
     splashversion->labelsize (12);
     splashversion->box (FL_NO_BOX);
     splashversion->align (FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);
     Splash->add (pbut);
     Splash->add (splashtext);
     Splash->add (splashversion);
     Splash->show();
     }
     Spiral::Core::ApplicationPaths *paths = Spiral::Core::ApplicationPaths::Get();
     if (!pluginPath.empty()) paths->UsePlugins(pluginPath);
     const Spiral::Core::SearchPaths plugins = paths->For(Spiral::Core::ApplicationPaths::Plugins);
     const Spiral::Core::SearchPaths backends = paths->For(Spiral::Core::ApplicationPaths::Backends);
     // Audio backend modules sit beside the device plugins under audio/;
     // compiled-in backends are already registered and a module of the
     // same name yields.
     Spiral::Core::AudioBackendRegistry::Get()->LoadModules(backends);
     // MIDI backends under midi/; the preference names one, else the
     // first that is not the dummy. MidiPlugin opens the device itself.
     Spiral::Core::MidiBackendRegistry::Get()->LoadModules(backends);
     Spiral::Core::MidiDevice::SetBackendName(SpiralInfo::MIDIBACKEND);
	Spiral::Core::MidiDevice::SetDeviceName(SpiralInfo::MIDIFILE);
	Spiral::Core::MidiDevice::Init("SpiralModular", Spiral::Core::MidiDevice::READ);
	Spiral::Panels::PanelWindow::Provide();

	// Devices under dsp/, panels under panels/; a panel needs no device
     // module to load, it pairs by ID when a device is made.
     Spiral::Core::DeviceClassRegistry::Get()->LoadModules(plugins);
	const vector<Spiral::Core::DeviceClass*> &Devices = Spiral::Core::DeviceClassRegistry::Get()->Classes();

	for (
	     vector<Spiral::Core::DeviceClass*>::const_iterator i=Devices.begin();
	     i!=Devices.end();
	     i++
	     ) {
         const Spiral::Core::DeviceClass *info = *i;
         int ID = info->ID;
         if (ID == SubPatchDevice::Class().ID)
			continue;

		if (SpiralInfo::USEPLUGINLIST && !ListedModule(info->Module)) continue;

		{
	    #ifdef DEBUG_PLUGINS
            cerr << ID << " = Plugin [" << info->Module << "]" << endl;
	    #endif
            Fl_ToolButton *NewButton = new Fl_ToolButton (0, 0, Width, Height, "");
            // we can't set user data, because the callback uses it
            // NewButton->user_data ((void*)(this));
            NewButton->labelsize (1);
            Fl_Image *icon = Fl_DeviceGUI::IconFile(info->IconName, 36);
            if (!icon)
            {
                Fl_Pixmap builtin(info->Icon);
                icon = builtin.copy(builtin.w(), builtin.h());
            }

            NewButton->image(icon);
            string GroupName = info->Category;
            Fl_Pack* the_group=NULL;
            // find or create this group, and add an icon
            map<string,Fl_Pack*>::iterator gi = m_PluginGroupMap.find (GroupName);

			if (gi == m_PluginGroupMap.end()) {
               the_group = new Fl_Pack (m_GroupTab->x(), 16, m_GroupTab->w(), m_GroupTab->h() - 15, GroupName.c_str());
               the_group->type(FL_HORIZONTAL);

		the_group->copy_label(GroupName.c_str());
               the_group->labelsize(8);

               the_group->color(SpiralInfo::GUICOL_Button);
               the_group->user_data((void*)(this));
               //m_GroupTab->add(the_group);
               m_GroupTab->value(the_group);
               m_PluginGroupMap[GroupName]=the_group;
            }
            else
				the_group = gi->second;

			NewButton->type (0);
            NewButton->box (FL_NO_BOX);
            NewButton->down_box (FL_NO_BOX);
            //NewButton->color(SpiralInfo::GUICOL_Button);
            //NewButton->selection_color(SpiralInfo::GUICOL_Button);
            the_group->add (NewButton);
            the_group->end();

            // we need to keep tooltips stored outside their widgets - widgets just have a pointer
            // I haven't done anything about cleaning up these strings - which may cause memory leaks?
            // But m_DeviceVec - which, I assume, would be used to keep track of / clean up the dynamicly
            //     created NewButton widgets isn't cleaned up either, so we might have 2 memory leaks
            //     involved? - but then again, they might be automatically deallocated because they're
            //     in another widget, in which case there's just one memory leak to deal with. (andy)
            string* PluginName = new string (info->Name);
            string::size_type p;

			NewButton->tooltip (PluginName->c_str());
            // Slashes have significance to the menu widgets, remove them from the GroupName
            while ((p = GroupName.find ('/')) != string::npos)
                  GroupName = GroupName.replace (p, 1, " and ");

			string MenuEntry = "Plugins/" + GroupName + "/" + *PluginName;
            MenuAdd (MenuEntry, cb_NewDeviceFromMenu, &Numbers[ID], 0);
            // when help is working better - this will put the plugins into the help menu
            // MenuEntry = "Help/" + MenuEntry;
            // m_MainMenu->add (MenuEntry.c_str(), 0, NULL, &Numbers[ID], 0);

            // Add the plugins to the canvas menu
            m_Canvas->AddPluginName (MenuEntry, info->ID);
            // this overwrites the widget's user_data with that specified for the callback
            // so we can't use it for other purposes
            NewButton->callback ((Fl_Callback*)cb_NewDevice, &Numbers[ID]);
            NewButton->show();
            // Nothing else ever touches m_DeviceVec - is this right??? (andy)
            m_DeviceVec.push_back (NewButton);
            the_group->redraw();
            // m_NextPluginButton++;
            Fl::check();

			if (splashtext)
				splashtext->label (PluginName->c_str());

			if (Splash)
				Splash->redraw();
         }
     }

	map<string,Fl_Pack*>::iterator PlugGrp;

	for (PlugGrp = m_PluginGroupMap.begin(); PlugGrp!= m_PluginGroupMap.end(); ++PlugGrp) {
         m_GroupTab->add (PlugGrp->second);
         PlugGrp->second->add (new Fl_Box (0, 0, 600, 100, ""));
         PlugGrp->second->end();
     }

	m_GroupTab->end();
     Fl_Group::current(0);
     // try to show the SpiralSound group
     PlugGrp = m_PluginGroupMap.find("SpiralSound");
     // can't find it - show the first plugin group
     if (PlugGrp==m_PluginGroupMap.end()) PlugGrp=m_PluginGroupMap.begin();

	m_GroupTab->value(PlugGrp->second);
     MenuDropPlaceholders();
     m_Canvas->AddAboutPatch();

	if (Splash)
     {
            Splash->hide();
            delete Splash;
     }
}

//////////////////////////////////////////////////////////

DeviceGUIInfo SynthModular::BuildDeviceGUIInfo(PluginInfo &PInfo)
{
	DeviceGUIInfo Info;
	int Height=Fl_DeviceGUI::HeightFor(max(PInfo.NumInputs, PInfo.NumOutputs));

	// Make the guiinfo struct
	Info.SavedInputs  = PInfo.SavedInputs;
	Info.SavedOutputs = PInfo.SavedOutputs;
	Info.XPos       = 0;
	Info.YPos       = 0;
	Info.Width      = 40;
	Info.Height     = Height;
	Info.NumInputs  = PInfo.NumInputs;
	Info.NumOutputs = PInfo.NumOutputs;
	Info.Name       = PInfo.Name;
	Info.PortTips   = PInfo.PortTips;
	Info.PortTypes  = PInfo.PortTypes;

	return Info;
}

//////////////////////////////////////////////////////////

static int RemapLoadedId(bool remap, map<int,int> &ids, int id)
{
	if (!remap)
		return id;

	map<int,int>::iterator found = ids.find(id);

	if (found == ids.end())
		return id;

	return found->second;
}

static void NoteUnavailablePort(map<int,DeviceWin*> &devs, int id, bool input, int port)
{
	if (port < 0)
		return;

	map<int,DeviceWin*>::iterator found = devs.find(id);

	if (found == devs.end() || !found->second->m_Device)
		return;

	found->second->m_Device->RestoreUnavailablePorts(input ? port + 1 : 0, input ? 0 : port + 1);
}

typedef map<int, set<int> > GainOutputs;

static void PrepareLoadedWires(iostream &s, bool merge, map<int,DeviceWin*> &devs, map<int,int> &remap,
                               const Fl_Canvas *canvas, GainOutputs &gains)
{
	streampos mark = s.tellg();

	if (mark < streampos(0))
		return;

	int num = 0;
	s >> num;
	if (!s)
	{
		s.clear();
		s.seekg(mark);

		return;
	}

	bool eight = num == -1;

	if (eight)
	{
		int version = 0;
		s >> version >> num;
	}

	if (num < 0)
		num = 0;

	for (int n = 0; n < num; n++)
	{
		int outId, inId, outPort, inPort, dummy;
		int outTerm = 0, inTerm = 0;

		s >> outId >> dummy >> outPort;

		if (eight)
			s >> outTerm;

		s >> inId >> dummy >> inPort;

		if (eight)
			s >> inTerm;

		if (!s)
			break;

		if (merge && (remap.find(outId) == remap.end() || remap.find(inId) == remap.end()))
			continue;

		outPort = canvas->LoadedOutputPort(outId, outPort);
		outId = RemapLoadedId(merge, remap, outId);
		inId = RemapLoadedId(merge, remap, inId);
		NoteUnavailablePort(devs, outId, false, outPort);
		NoteUnavailablePort(devs, inId, true, inPort);
		GainOutputs::iterator gain = gains.find(outId);
		if (gain != gains.end() && outPort >= 0 &&
		    outPort < devs.find(outId)->second->m_Device->GetPluginInfo().NumOutputs)
			gain->second.insert(outPort);
	}

	s.clear();
	s.seekg(mark);
}

DeviceWin* SynthModular::NewDeviceWin(int n, int x, int y, bool unavailable)
{
	DeviceWin *nlw = new DeviceWin;
	const Spiral::Core::DeviceClass* Plugin=Spiral::Core::DeviceClassRegistry::Get()->Find(n);
	bool missing = false;

	nlw->m_Device = NULL;
	if (Plugin && !unavailable)
		nlw->m_Device=Plugin->CreateInstance();

	if (!nlw->m_Device)
	{
		missing = true;
		nlw->m_Device = new UnavailablePlugin(n);
	}

	nlw->m_Device->SetUpdateCallback(cb_Update);
	nlw->m_Device->SetParent((void*)this);

	if ( nlw->m_Device->IsAudioDriver() )
	{
		AudioDriver *driver = ((AudioDriver*)nlw->m_Device);
		driver->SetChangeBufferAndSampleRateCallback(cb_ChangeBufferAndSampleRate);
	}

	PluginInfo PInfo    = nlw->m_Device->Initialise(&m_Info);
	/* Toolbar Fl_Pack ctors leave Fl_Group::current() on the pack.
	   Constructing the plugin GUI then parents it into the toolbar
	   during the click handler — crash or a window that cannot expand. */
	Fl_Group *prev = Fl_Group::current();
	Fl_Group::current(0);
	const Spiral::Core::PanelClass *Panel = missing ? NULL : Spiral::Core::PanelRegistry::Get()->Find(n);
	// A device with no editor gets a bare device window; a missing plugin
	// gets no editor and no icon.

	SpiralGUIType *temp = Panel ? Panel->Open(nlw->m_Device) : NULL;

	if (temp)
		temp->end();

	Fl_Image *Pix       = (!missing && Plugin) ? Fl_DeviceGUI::CollapsedIcon(*Plugin) : NULL;
	nlw->m_PluginID     = n;

	if (temp)
		temp->position(x+10,y);

	DeviceGUIInfo Info=BuildDeviceGUIInfo(PInfo);

	Info.XPos       = x; //TOOLBOX_WIDTH+(rand()%400);
	Info.YPos       = y; //rand()%400;

	nlw->m_DeviceGUI = new Fl_DeviceGUI(Info, temp, Pix, nlw->m_Device->IsTerminal());
	if (Spiral::Panels::PanelWindow *panel = dynamic_cast<Spiral::Panels::PanelWindow *>(temp))
	{
		if (dynamic_cast<Spiral::Core::MidiRoutable *>(nlw->m_Device))
			panel->SetConfigAction(cb_MidiSettings, nlw->m_DeviceGUI, "MIDI settings");
		else if (dynamic_cast<OutputPlugin *>(nlw->m_Device))
			panel->SetConfigAction(cb_OutputSettings, nlw->m_DeviceGUI, "Output settings");
	}
	nlw->m_DeviceGUI->end();
	Fl_Group::current(prev);
	Fl_Canvas::SetDeviceCallbacks(nlw->m_DeviceGUI, m_Canvas);
	m_Canvas->add(nlw->m_DeviceGUI);
	m_Canvas->redraw();

	return nlw;
}

//////////////////////////////////////////////////////////

void SynthModular::AddDevice(int n, int x=-1, int y=-1)
{
	if (m_Canvas->Page() != -1 && RootOnlyDevice(n))
		return;

	if (x==-1)
	{
		x = m_CanvasScroll->x()+50;
		y = m_CanvasScroll->y()+50;
	}

	DeviceWin* temp = NewDeviceWin(n,x,y);

	if (temp)
	{
		int ID=m_NextID++;
		//cerr<<"adding device "<<ID<<endl;
		temp->m_DeviceGUI->SetID(ID);
		temp->m_Device->SetUpdateInfoCallback(ID,cb_UpdatePluginInfo);
		m_DeviceWinMap[ID]=temp;
		m_Canvas->SetPageOf(ID, m_Canvas->Page());

		Spiral::Panels::PanelWindow *window = dynamic_cast<Spiral::Panels::PanelWindow *>(temp->m_DeviceGUI->GetPluginWindow());
		OptionalInputs *optional = dynamic_cast<OptionalInputs *>(temp->m_Device);
		std::map<int, bool> inputs;

		if (window && window->GetPanel())
			window->GetPanel()->StartInputs(inputs);
		for (std::map<int, bool>::const_iterator i = inputs.begin(); optional && i != inputs.end(); ++i)
			optional->OfferInput(i->first, i->second);
	}
}

//////////////////////////////////////////////////////////

DeviceWin* SynthModular::NewComment(int n, int x, int y)
{
	DeviceWin *nlw = new DeviceWin;

	nlw->m_Device=NULL;
	nlw->m_PluginID  = COMMENT_ID;

	DeviceGUIInfo Info;

	Info.XPos       = x;
	Info.YPos       = y;
	Info.Width      = 50;
	Info.Height     = 20;
	Info.NumInputs  = 0;
	Info.NumOutputs = 0;
	Info.Name = "";

	Fl_Group *prev = Fl_Group::current();
	Fl_CommentGUI *comment = new Fl_CommentGUI(Info, NULL, NULL);
	comment->SetPatchID(Spumoni::GenerateUUID());
	nlw->m_DeviceGUI = comment;
	nlw->m_DeviceGUI->end();
	Fl_Group::current(prev);

	Fl_Canvas::SetDeviceCallbacks(nlw->m_DeviceGUI, m_Canvas);
	m_Canvas->add(nlw->m_DeviceGUI);
	m_Canvas->redraw();

	return nlw;
}

//////////////////////////////////////////////////////////

DeviceWin* SynthModular::NewSubPatch(
		int x,
		int y,
		const string &name,
		SubPatchDevice *device,
		const Spiral::Core::SubPatchConfig &config
	)
{
	DeviceWin *nlw = new DeviceWin;
	nlw->m_Device = device;
	nlw->m_PluginID = SubPatchDevice::Class().ID;
	device->SetUpdateCallback(cb_Update);
	device->SetParent((void*)this);
	device->SetMemberStep(cb_RunDevice, this);
	device->SetPanelLookup(BoundChild);
	device->Voices().SetLookup(cb_FindDevice, this);
	device->Initialise(&m_Info);
	device->SetConfig(config);
	device->PortsChanged();

	const PluginInfo &edge = device->GetPluginInfo();
	DeviceGUIInfo Info;

	Info.XPos = x;
	Info.YPos = y;
	Info.NumInputs = edge.NumInputs;
	Info.NumOutputs = edge.NumOutputs;
	Info.PortTips = edge.PortTips;
	Info.PortTypes = edge.PortTypes;
	const int ports = Info.NumInputs > Info.NumOutputs ? Info.NumInputs : Info.NumOutputs;
	Info.Width = 80;
	Info.Height = 20 + ports * 12;
	Info.Name = name;

	Fl_Group *prev = Fl_Group::current();
	Fl_Group::current(NULL);
	const Spiral::Core::PanelClass *Panel = Spiral::Core::PanelRegistry::Get()->Find(nlw->m_PluginID);
	SpiralGUIType *panel = Panel ? Panel->Open(device) : NULL;

	if (panel)
		panel->end();

	Fl_Group::current(prev);

	if (panel)
		panel->position(x + 10, y);

	nlw->m_DeviceGUI = new Fl_DeviceGUI(Info, panel, NULL);
	nlw->m_DeviceGUI->end();
	Fl_Group::current(prev);
	if (Spiral::Panels::PanelWindow *window = dynamic_cast<Spiral::Panels::PanelWindow *>(panel))
		window->SetConfigAction(cb_SubPatchSettings, nlw->m_DeviceGUI);
	nlw->m_DeviceGUI->SetName(name);
	Fl_Canvas::SetDeviceCallbacks(nlw->m_DeviceGUI, m_Canvas);
	m_Canvas->add(nlw->m_DeviceGUI);
	m_Canvas->redraw();

	return nlw;
}

static int EdgePort(
		Fl_Canvas *canvas,
		vector<BoundaryPort> &ports,
		bool input,
		int holder,
		int port
	)
{
	for (size_t k = 0; k < ports.size(); ++k)
		if (ports[k].InnerID == holder && ports[k].InnerPort == port)
			return (int)k;

	const string label = canvas->PortName(holder, input, port);
	string name = label;

	for (unsigned suffix = 2; !name.empty(); ++suffix)
	{
		bool taken = false;

		for (size_t k = 0; k < ports.size() && !taken; ++k)
			taken = ports[k].Name == name;

		if (!taken)
			break;

		char number[16];

		snprintf(number, sizeof number, " %u", suffix);
		name = label + number;
	}

	ports.push_back(BoundaryPort(holder, port, name,
		canvas->IsEventPort(holder, input, port) ? "MusicalEventPort" : "AudioPort"));
	return (int)ports.size() - 1;
}

bool SynthModular::ContainsRootOnlyDevice(int id) const
{
	map<int, DeviceWin *>::const_iterator win = m_DeviceWinMap.find(id);
	if (win == m_DeviceWinMap.end())
		return false;

	if (!m_Canvas->IsBox(id))
	{
		if (UnavailablePlugin *missing = dynamic_cast<UnavailablePlugin *>(win->second->m_Device))
			if (missing->Definition().HasValue("id"))
				return RootOnlyDevice(missing->Definition());
		return RootOnlyDevice(win->second->m_PluginID);
	}

	for (map<int, DeviceWin *>::const_iterator child = m_DeviceWinMap.begin(); child != m_DeviceWinMap.end();
		++child)
		if (m_Canvas->PageOf(child->first) == id && ContainsRootOnlyDevice(child->first))
			return true;
	return false;
}

void SynthModular::GroupSelection(const string &title, const Spiral::File::DocumentSection *instrument)
{
	const CanvasGroup selection = m_Canvas->Selection();
	const int page = m_Canvas->Page();
	std::set<int> members;
	int left = 0, top = 0, right = 0, bottom = 0;

	for (size_t s = 0; s < selection.m_DeviceIds.size(); ++s)
	{
		map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(selection.m_DeviceIds[s]);

		if (i == m_DeviceWinMap.end() || !i->second->m_DeviceGUI)
			continue;

		if (ContainsRootOnlyDevice(i->first))
			continue;

		Fl_DeviceGUI *gui = i->second->m_DeviceGUI;
		if (members.empty() || gui->x() < left)
			left = gui->x();

		if (members.empty() || gui->y() < top)
			top = gui->y();

		if (members.empty() || gui->x() + gui->w() > right)
			right = gui->x() + gui->w();

		if (members.empty() || gui->y() + gui->h() > bottom)
			bottom = gui->y() + gui->h();

		members.insert(i->first);
	}

	if (members.empty())
		return;

	SubPatchDevice *box = new SubPatchDevice;
	if (instrument)
		box->Document = *instrument;
	const vector<CanvasWire> &wires = m_Canvas->Wires();

	for (size_t w = 0; w < wires.size(); ++w)
	{
		const int source = m_Canvas->Holder(wires[w].OutputID, page);
		const int dest = m_Canvas->Holder(wires[w].InputID, page);
		const bool fromInside = members.count(source) != 0, toInside = members.count(dest) != 0;

		if (fromInside == toInside)
			continue;

		const int holder = fromInside ? source : dest;
		const int port = fromInside ? m_Canvas->PortThrough(source, false, wires[w].OutputID, wires[w].OutputPort)
		                            : m_Canvas->PortThrough(dest, true, wires[w].InputID, wires[w].InputPort);

		if (port < 0)
			continue;

		EdgePort(m_Canvas, fromInside ? box->Outputs : box->Inputs, !fromInside, holder, port);
	}

	vector<pair<BoundaryPort *, int> > rebound;
	SubPatchDevice *outer = m_Canvas->Box(page);

	for (int input = 1; outer && input >= 0; --input)
	{
		vector<BoundaryPort> &edge = input ? outer->Inputs : outer->Outputs;

		for (size_t k = 0; k < edge.size(); ++k)
			if (members.count(edge[k].InnerID))
				rebound.push_back(make_pair(&edge[k], EdgePort(m_Canvas, input ? box->Inputs : box->Outputs,
					input != 0, edge[k].InnerID, edge[k].InnerPort)));
	}

	const int ID = m_NextID++;
	DeviceWin *win = NewSubPatch((left + right) / 2 - 50, (top + bottom) / 2 - 20, title, box,
		Spiral::Core::SubPatchConfig());
	win->m_DeviceGUI->SetID(ID);
	m_DeviceWinMap[ID] = win;
	m_Canvas->SetBox(ID, box);
	m_Canvas->SetPageOf(ID, page);

	for (std::set<int>::iterator m = members.begin(); m != members.end(); ++m)
		m_Canvas->SetPageOf(*m, ID);

	for (size_t r = 0; r < rebound.size(); ++r)
	{
		rebound[r].first->InnerID = ID;
		rebound[r].first->InnerPort = rebound[r].second;
	}

	m_Canvas->ShowPage(page);
}

void SynthModular::UngroupSelection()
{
	const CanvasGroup selection = m_Canvas->Selection();
	if (selection.m_DeviceIds.size() != 1)
		return;

	{
		const int box = selection.m_DeviceIds[0];
		map<int,DeviceWin*>::iterator win = m_DeviceWinMap.find(box);
		const SubPatchDevice *ungrouped = m_Canvas->Box(box);

		if (win == m_DeviceWinMap.end() || !ungrouped)
			return;

		const int page = m_Canvas->PageOf(box);
		if (page != -1 && ContainsRootOnlyDevice(box))
			return;

		for (
				map<int,DeviceWin*>::iterator m = m_DeviceWinMap.begin();
				m != m_DeviceWinMap.end();
				++m
			)

			if (m_Canvas->PageOf(m->first) == box)
				m_Canvas->SetPageOf(m->first, page);

		for (
				map<int,DeviceWin*>::iterator q = m_DeviceWinMap.begin();
				q != m_DeviceWinMap.end();
				++q
			)
		{
			SubPatchDevice *outer = m_Canvas->Box(q->first);
			if (!outer || q->first == box)
				continue;

			for (int input = 1; input >= 0; --input)
			{
				vector<BoundaryPort> &ports = input ? outer->Inputs : outer->Outputs;
				const vector<BoundaryPort> &through = input ? ungrouped->Inputs : ungrouped->Outputs;

				for (size_t k = 0; k < ports.size(); ++k)
					if (ports[k].InnerID == box && ports[k].InnerPort >= 0 && ports[k].InnerPort < (int)through.size())
					{
						ports[k].InnerID = through[ports[k].InnerPort].InnerID;
						ports[k].InnerPort = through[ports[k].InnerPort].InnerPort;
					}
			}
		}

		pthread_mutex_lock(&m_CycleLock);
		ClearVoices();
		pthread_mutex_unlock(&m_CycleLock);
		m_Canvas->RemoveBox(box);
		Fl_DeviceGUI::Kill(win->second->m_DeviceGUI);
	}

	m_Canvas->ShowPage(m_Canvas->Page());
}

void SynthModular::AddEventInput()
{
	const int box = m_Canvas->Page();
	SubPatchDevice *edited = m_Canvas->Box(box);
	if (!edited)
		return;

	string name = "Events";

	for (unsigned suffix = 2; ; ++suffix)
	{
		bool taken = false;

		for (size_t k = 0; k < edited->Inputs.size() && !taken; ++k)
			taken = edited->Inputs[k].Name == name;

		if (!taken)
			break;

		char number[16];

		snprintf(number, sizeof number, "Events %u", suffix);
		name = number;
	}

	const int before = m_NextID;
	AddDevice(289);

	if (m_NextID == before)
		return;

	m_Canvas->AddBoxPort(box, true, name, "MusicalEventPort");
	m_Canvas->BindBoxPort(box, true, (int)m_Canvas->Box(box)->Inputs.size() - 1, m_NextID - 1, 0);
}

void SynthModular::SyncSubPatches()
{
	bool changed = false;

	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
	{
		SubPatchDevice *device = m_Canvas->Box(i->first);
		if (!device)
			continue;

		const Spiral::Core::SubPatchConfig was = device->Config();

		if (!device->TakeSettings())
			continue;

		if (device->Config().Mode != was.Mode)
			m_Canvas->SetBoxMode(i->first, device->Config().Mode);

		if (device->Config().Voices != was.Voices)
			m_Canvas->SetBoxVoices(i->first, device->Config().Voices);
		if (device->Config().PolyOutput != was.PolyOutput || device->Config().BufferFrames != was.BufferFrames
		    || device->Config().Link != was.Link)
			m_VoicesStale = true;

		changed = true;
	}

	if (changed && m_Drawer)
		m_Drawer->Refresh();
}

VoicePool *SynthModular::PoolFor(int id, long &voices)
{
	voices = 1;
	map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(id);

	if (i == m_DeviceWinMap.end() || !i->second->m_Device || i->second->m_Device->IsAudioDriver()
	    || dynamic_cast<VoiceSumInput *>(i->second->m_Device)
	    || (HostIO(i->second->m_PluginID) && !dynamic_cast<VoiceOutputSource *>(i->second->m_Device)) || m_Canvas->IsBox(id))
		return NULL;

	for (
			int page = m_Canvas->PageOf(id), depth = 0;
			page != -1 && depth < 64;
			page = m_Canvas->PageOf(page), ++depth
		)
	{
		SubPatchDevice *box = m_Canvas->Box(page);
		if (box && m_Canvas->Owns(page) && box->Config().Voices > 0)
		{
			voices = box->Config().Voices;

			return &box->Voices();
		}
	}

	voices = m_PatchVoices ? m_PatchVoices : 1;

	return &m_PatchPool;
}

SpiralPlugin *SynthModular::cb_FindDevice(int id, void *)
{
	map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(id);

	return i == m_DeviceWinMap.end() ? NULL : i->second->m_Device;
}

void SynthModular::ClearVoices(bool rebuilding)
{
	std::set<VoicePool *> pools;

	for (map<int, VoicePool *>::iterator p = m_VoicePools.begin(); p != m_VoicePools.end(); ++p)
		pools.insert(p->second);

	for (std::set<VoicePool *>::iterator p = pools.begin(); p != pools.end(); ++p)
		(*p)->Clear(rebuilding);

	m_VoicePools.clear();

	if (m_BufferedInputs.empty())
		return;

	const vector<CanvasWire> &wires = m_Canvas->Wires();
	for (size_t w = 0; w < wires.size(); ++w)
		if (m_BufferedInputs.count(std::make_pair(wires[w].InputID, wires[w].InputPort)))
		{
			CanvasWire wire = wires[w];
			cb_Connection_i(m_Canvas, &wire);
		}

	m_BufferedInputs.clear();
	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
		if (SubPatchDevice *box = m_Canvas->Box(i->first))
			box->ClearBuffers();
}

void SynthModular::SetPatchVoices(unsigned voices)
{
	m_PatchVoices = voices;
	m_VoicesStale = true;

	if (m_Drawer)
		m_Drawer->SetPatchVoices(voices, voices ? voices : 1);
}

void SynthModular::cb_PatchVoices(unsigned voices, void *data)
{
	((SynthModular *)data)->SetPatchVoices(voices);
}

namespace
{
	struct DeviceVoices
	{
		DeviceVoices(): Pool(NULL), PoolWidth(1), Width(1) {}
		VoicePool *Pool;
		long PoolWidth, Width;
		vector<DeviceVoices *> Consumers;
	};

	bool CarriesVoices(SpiralPlugin *source, int port)
	{
		VoiceOutputSource *outputs = dynamic_cast<VoiceOutputSource *>(source);
		if (!outputs)
			return true;

		const Sample *second = outputs->VoiceOutput(port, 1);
		return second && second != outputs->VoiceOutput(port, 0);
	}

	void WidenConsumers(map<int,DeviceVoices> &devices)
	{
		vector<DeviceVoices *> pending;
		for (map<int,DeviceVoices>::iterator i = devices.begin(); i != devices.end(); ++i)
			if (i->second.Width > 1)
				pending.push_back(&i->second);

		for (size_t i = 0; i < pending.size(); ++i)
		{
			const DeviceVoices &source = *pending[i];
			for (size_t n = 0; n < source.Consumers.size(); ++n)
			{
				DeviceVoices *dest = source.Consumers[n];
				if (dest->Width < source.Width)
				{
					dest->Width = source.Width;
					pending.push_back(dest);
				}
			}
		}
	}
}

void SynthModular::RouteBufferedOutput(const CanvasWire &wire, SubPatchOutputRoute &route)
{
	int page = m_Canvas->PageOf(wire.OutputID);
	for (unsigned depth = 0; page != -1 && depth < 64; ++depth, page = m_Canvas->PageOf(page))
	{
		if (m_Canvas->Holder(wire.InputID, page) != -1)
			break;

		SubPatchDevice *box = m_Canvas->Box(page);
		if (box && box->UsesBuffers())
			route.Boxes.push_back(box);
	}

	SpiralPlugin *input = cb_FindDevice(wire.InputID, this);
	if (input && !route.Boxes.empty())
	{
		if (input->IsEventPort(true, wire.InputPort))
			input->SetEventInput(wire.InputPort, route.Buffer(input->GetEventInput(wire.InputPort)));
		else
			input->SetInput(wire.InputPort, route.Buffer(input->GetInput(wire.InputPort)));
		m_BufferedInputs.insert(std::make_pair(wire.InputID, wire.InputPort));
	}
}

void SynthModular::ConfigureBufferedOutputs()
{
	if (m_BufferedInputs.empty())
		return;
	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
		if (SubPatchDevice *box = m_Canvas->Box(i->first))
			if (box->UsesBuffers())
				box->ConfigureBuffers(box->Config().BufferFrames);
}

void SynthModular::RebuildVoices()
{
	m_VoicesStale = false;
	bool pooled = !m_VoicePools.empty();
	bool buffered = !m_BufferedInputs.empty();
	pthread_mutex_lock(&m_CycleLock);

	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); !pooled && i != m_DeviceWinMap.end(); ++i)
	{
		long width;
		PoolFor(i->first, width);
		SubPatchDevice *box = m_Canvas->Box(i->first);
		pooled = width > 1;
		buffered = buffered || (box && box->UsesBuffers());
	}

	const vector<CanvasWire> &wires = m_Canvas->Wires();
	if (!pooled)
	{
		if (buffered)
		{
			ClearVoices();
			for (size_t w = 0; w < wires.size(); ++w)
			{
				SubPatchOutputRoute route;
				RouteBufferedOutput(wires[w], route);
			}

			ConfigureBufferedOutputs();
		}

		m_VoiceTopology = m_Canvas->Topology();
		pthread_mutex_unlock(&m_CycleLock);
		return;
	}

	pthread_mutex_unlock(&m_CycleLock);

	FinishLoading();
	FreezeAll();
	map<int,DeviceVoices> devices;
	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
	{
		DeviceVoices &device = devices[i->first];
		SpiralPlugin *plugin = i->second->m_Device;
		device.Pool = PoolFor(i->first, device.PoolWidth);
		if (dynamic_cast<VoiceOutputSource *>(plugin))
		{
			device.Width = device.PoolWidth;
			plugin->SetVoice(plugin, 0, device.Width);
		}
	}

	vector<bool> separate(wires.size(), false);
	for (size_t w = 0; w < wires.size(); ++w)
	{
		const CanvasWire &wire = wires[w];
		DeviceVoices &source = devices[wire.OutputID];
		DeviceVoices &dest = devices[wire.InputID];

		if (!dest.Pool)
			continue;

		SpiralPlugin *input = cb_FindDevice(wire.InputID, this);
		if (input->IsEventPort(true, wire.InputPort))
		{
			separate[w] = source.Pool == dest.Pool;
			dest.Width = dest.PoolWidth;
			continue;
		}

		const Fl_Canvas::OutputRouting route = m_Canvas->OutputRoute(wire);
		separate[w] = route == Fl_Canvas::SeparateVoices
					  || (route == Fl_Canvas::WithinPatch && source.Pool == dest.Pool);
		if (separate[w] && !dynamic_cast<VoiceOutputSource *>(input)
		    && CarriesVoices(cb_FindDevice(wire.OutputID, this), wire.OutputPort))
			source.Consumers.push_back(&dest);
	}

	WidenConsumers(devices);

	ClearVoices(true);
	for (map<int,DeviceWin*>::iterator i = m_DeviceWinMap.begin(); i != m_DeviceWinMap.end(); ++i)
	{
		DeviceVoices &route = devices[i->first];
		SpiralPlugin *device = i->second->m_Device;
		if (!route.Pool || route.Width == 1)
		{
			if (dynamic_cast<VoiceCopySource *>(device))
				device->SetVoice(device, 0, 1);
			continue;
		}

		const Spiral::Core::DeviceClass *kind = Spiral::Core::DeviceClassRegistry::Get()->Find(i->second->m_PluginID);
		if (!kind || dynamic_cast<UnavailablePlugin *>(device))
			continue;

		route.Pool->Add(i->first, device, *kind, (unsigned)route.Width, &m_Info, m_Sidecars);
		m_VoicePools[i->first] = route.Pool;
	}

	for (int pass = 0; pass < 2; ++pass)
		for (size_t w = 0; w < wires.size(); ++w)
		{
			map<int,VoicePool *>::iterator source = m_VoicePools.find(wires[w].OutputID);
			map<int,VoicePool *>::iterator dest = m_VoicePools.find(wires[w].InputID);
			VoicePool *from = source == m_VoicePools.end() ? NULL : source->second;
			const VoicePool::Wire wire = {wires[w].OutputID, wires[w].OutputPort, wires[w].InputID, wires[w].InputPort};

			SpiralPlugin *input = cb_FindDevice(wire.InputID, this);
			if (!input)
				continue;

			const bool events = input->IsEventPort(true, wire.InputPort);
			if (pass == 0)
			{
				if (from && !separate[w] && !events)
					from->SumOut(wire, m_Info.BUFSIZE);
				continue;
			}

			SubPatchOutputRoute route;
			RouteBufferedOutput(wires[w], route);
			if (dest != m_VoicePools.end())
				dest->second->FeedFrom(wire, separate[w] ? from : NULL, route);
		}

	ConfigureBufferedOutputs();
	m_VoiceTopology = m_Canvas->Topology();
	ThawAll();
}

void SynthModular::SyncVoices()
{
	if (m_VoicePools.empty() || m_Canvas->Topology() != m_VoiceTopology)
		return;

	std::set<VoicePool *> pools;

	for (map<int, VoicePool *>::iterator p = m_VoicePools.begin(); p != m_VoicePools.end(); ++p)
		pools.insert(p->second);

	bool rebuild = false;
	pthread_mutex_lock(&m_CycleLock);

	for (std::set<VoicePool *>::iterator p = pools.begin(); p != pools.end() && !rebuild; ++p)
		rebuild = !(*p)->Follow();

	pthread_mutex_unlock(&m_CycleLock);

	if (rebuild)
		RebuildVoices();
}

void SynthModular::cb_Group(Fl_Widget *o, void *v)
{
	SynthModular *synth = (SynthModular *)v;
	const CanvasGroup selection = synth->m_Canvas->Selection();
	size_t blocked = 0;

	for (size_t s = 0; s < selection.m_DeviceIds.size(); ++s)
	{
		map<int,DeviceWin*>::iterator i = synth->m_DeviceWinMap.find(selection.m_DeviceIds[s]);

		if (i != synth->m_DeviceWinMap.end() && synth->ContainsRootOnlyDevice(i->first))
			++blocked;
	}

	if (blocked && blocked == selection.m_DeviceIds.size())
	{
		fl_alert("You can't group JACK, Output, MIDI, Keyboard, Matrix or Sequencer into a SubPatch.");

		return;
	}

	if (blocked && fl_choice("You can't group JACK, Output, MIDI, Keyboard, Matrix or Sequencer into a SubPatch.\n"
		"Continue without them?", "Cancel", "Continue", NULL) != 1)

		return;

	const char *title = fl_input("Group name:", "Group");
	if (title)
		synth->GroupSelection(title);
}

void SynthModular::cb_Ungroup(Fl_Widget *o, void *v)
{
	((SynthModular *)v)->UngroupSelection();
}

namespace
{
	class OutputRouteDialog: public Fl_Window
	{
	public:
		OutputRouteDialog(OutputPlugin &output, pthread_mutex_t &lock)
			: Fl_Window(210, 148, "Output settings"), m_Output(output), m_Lock(lock),
			  m_Driver(8, 29, 194, 22, "Driver"), m_Target(8, 71, 194, 22, "Destination"),
			  m_Close(143, 117, 59, 22, "Close")
		{
			pthread_mutex_lock(&m_Lock);
			const string backend = output.Backend();
			const string destination = output.Destination();
			pthread_mutex_unlock(&m_Lock);
			vector<string> drivers = Spiral::Core::AudioBackendRegistry::Get()->Names();
			drivers.insert(drivers.begin(), "Default");

			if (std::find(drivers.begin(), drivers.end(), backend) == drivers.end())
				drivers.push_back(backend);
			for (size_t i = 0; i < drivers.size(); ++i)
			{
				const int item = m_Driver.add("x");
				m_Driver.replace(item, drivers[i].c_str());

				if (drivers[i] == backend)
					m_Driver.value(item);
			}

			m_Target.value(destination.c_str());
			m_Driver.align(FL_ALIGN_TOP_LEFT);
			m_Target.align(FL_ALIGN_TOP_LEFT);
			m_Driver.labelsize(12);
			m_Driver.textsize(12);
			m_Target.labelsize(12);
			m_Target.textsize(12);
			m_Close.labelsize(12);
			m_Driver.callback(Changed, this);
			m_Target.when(FL_WHEN_ENTER_KEY | FL_WHEN_RELEASE);
			m_Target.callback(Changed, this);
			callback(Close, this);
			m_Close.callback(Close, this);
			end();
			set_modal();
		}

	private:
		OutputPlugin &m_Output;
		pthread_mutex_t &m_Lock;
		Fl_Choice m_Driver;
		Fl_Input m_Target;
		Fl_Button m_Close;

		static void Changed(Fl_Widget *, void *data)
		{
			OutputRouteDialog *dialog = static_cast<OutputRouteDialog *>(data);
			pthread_mutex_lock(&dialog->m_Lock);
			dialog->m_Output.SetRoute(dialog->m_Driver.text(), dialog->m_Target.value());
			const string target = dialog->m_Output.Destination();
			pthread_mutex_unlock(&dialog->m_Lock);
			dialog->m_Target.value(target.c_str());
		}

		static void Close(Fl_Widget *, void *data)
		{
			OutputRouteDialog *dialog = static_cast<OutputRouteDialog *>(data);
			Changed(NULL, data);
			dialog->hide();
		}
	};

	class MidiRouteDialog: public Fl_Window
	{
	public:
		MidiRouteDialog(Spiral::Core::MidiRoutable &device, SpiralPlugin &plugin, pthread_mutex_t &lock):
			Fl_Window(260, 215, "MIDI settings"), m_Device(device), m_Plugin(plugin), m_Lock(lock),
			m_Backend(8, 25, 244, 22, "Backend"), m_Source(8, 68, 244, 22, "Source"),
			m_Destination(8, 111, 244, 22, "Destination"), m_Close(194, 187, 58, 20, "Close"),
			m_Lanes(8, 159, 244, 22, "Use allocator at one voice")
		{
			Fl_Choice *choices[] = {&m_Backend, &m_Source, &m_Destination};
			for (unsigned i = 0; i < 3; ++i)
			{
				choices[i]->align(FL_ALIGN_TOP);
				choices[i]->textsize(12);
				choices[i]->labelsize(12);
				choices[i]->callback(Changed, this);
			}

			m_Backend.tooltip("Default follows the MIDI route in host settings.");
			m_Close.callback(Close, this);
			m_Lanes.labelsize(12);
			m_Lanes.tooltip(
				"When enabled, releasing the sounding key closes the gate. When disabled, the last held key resumes.");
			m_Lanes.callback(ChangedLanes, this);
			end();
			set_modal();
			Refresh();
			Fl::add_timeout(0.5, Poll, this);
		}

		~MidiRouteDialog()
		{
			Fl::remove_timeout(Poll, this);
		}

	private:
		static void Poll(void *data)
		{
			static_cast<MidiRouteDialog *>(data)->Refresh();
			Fl::repeat_timeout(0.5, Poll, data);
		}

		Spiral::Core::MidiRoutable &m_Device;
		SpiralPlugin &m_Plugin;
		pthread_mutex_t &m_Lock;
		Fl_Choice m_Backend, m_Source, m_Destination;
		Fl_Button m_Close;
		Fl_Check_Button m_Lanes;

		static void Fill(Fl_Choice &choice, vector<string> items, const string &first, const string &selected)
		{
			items.insert(items.begin(), first);
			if (!selected.empty() && std::find(items.begin(), items.end(), selected) == items.end())
				items.push_back(selected);
			bool same = choice.size() == (int)items.size() + 1;

			for (size_t i = 0; same && i < items.size(); ++i)
				same = items[i] == choice.text((int)i);
			if (!same)
				choice.clear();
			for (size_t i = 0; i < items.size(); ++i)
			{
				const int index = (int)i;
				if (!same)
				{
					choice.add("x");
					choice.replace(index, items[i].c_str());
				}

				if (items[i] == selected || (selected.empty() && i == 0))
					choice.value(index);
			}
		}

		void Refresh()
		{
			bool lanes;
			if (m_Plugin.GetChannelHandler()->Peek("Voice Lanes", 0, &lanes, sizeof(lanes)))
				m_Lanes.value(lanes);
			else
				m_Lanes.hide();

			const Spiral::Core::MidiRoute route = m_Device.Route();
			const bool own = route.Backend != "Default";
			const string host = own ? "" : Spiral::Core::MidiDevice::GetDeviceName();
			Fill(m_Backend, Spiral::Core::MidiBackendRegistry::Get()->Names(), "Default", route.Backend);
			Fill(m_Source, m_Device.MidiPorts(false), "(None)", own ? route.Source : host);
			Fill(m_Destination, m_Device.MidiPorts(true), "(None)", own ? route.Destination : host);
			if (own)
			{
				m_Source.activate();
				m_Destination.activate();
			}
			else
			{
				m_Source.deactivate();
				m_Destination.deactivate();
			}
		}

		static void ChangedLanes(Fl_Widget *, void *data)
		{
			MidiRouteDialog *dialog = static_cast<MidiRouteDialog *>(data);
			const bool lanes = dialog->m_Lanes.value() != 0;
			pthread_mutex_lock(&dialog->m_Lock);
			dialog->m_Plugin.GetChannelHandler()->SetDataAt("Voice Lanes", 0, &lanes, sizeof(lanes));
			dialog->m_Plugin.UpdateChannelHandler();
			pthread_mutex_unlock(&dialog->m_Lock);
		}

		static void Changed(Fl_Widget *widget, void *data)
		{
			MidiRouteDialog *dialog = static_cast<MidiRouteDialog *>(data);
			Spiral::Core::MidiRoute route = dialog->m_Device.Route();
			if (widget == &dialog->m_Backend)
				route.Backend = dialog->m_Backend.text();
			else if (widget == &dialog->m_Source)
				route.Source = dialog->m_Source.value() ? dialog->m_Source.text() : "";
			else
				route.Destination = dialog->m_Destination.value() ? dialog->m_Destination.text() : "";

			pthread_mutex_lock(&dialog->m_Lock);
			dialog->m_Device.SetRoute(route);
			pthread_mutex_unlock(&dialog->m_Lock);
			dialog->Refresh();
		}

		static void Close(Fl_Widget *, void *data)
		{
			static_cast<MidiRouteDialog *>(data)->hide();
		}
	};
}

void SynthModular::cb_OutputSettings(Fl_Widget *, void *data)
{
	Fl_DeviceGUI *view = static_cast<Fl_DeviceGUI *>(data);
	Fl_Canvas *canvas = static_cast<Fl_Canvas *>(view->parent());
	SynthModular *host = static_cast<SynthModular *>(canvas->user_data());
	map<int, DeviceWin *>::iterator found = host->m_DeviceWinMap.find(view->GetID());
	if (found == host->m_DeviceWinMap.end())
		return;

	OutputPlugin *output = dynamic_cast<OutputPlugin *>(found->second->m_Device);
	if (!output)
		return;

	Fl_Group *previous = Fl_Group::current();
	Fl_Group::current(NULL);
	OutputRouteDialog dialog(*output, host->m_CycleLock);
	Fl_Group::current(previous);
	dialog.show();
	while (dialog.shown())
		Fl::wait();
}

void SynthModular::cb_MidiSettings(Fl_Widget *, void *data)
{
	Fl_DeviceGUI *view = static_cast<Fl_DeviceGUI *>(data);
	Fl_Canvas *canvas = static_cast<Fl_Canvas *>(view->parent());
	SynthModular *host = static_cast<SynthModular *>(canvas->user_data());
	map<int, DeviceWin *>::iterator found = host->m_DeviceWinMap.find(view->GetID());
	if (found == host->m_DeviceWinMap.end())
		return;

	Spiral::Core::MidiRoutable *device = dynamic_cast<Spiral::Core::MidiRoutable *>(found->second->m_Device);
	if (!device)
		return;

	Fl_Group *previous = Fl_Group::current();
	Fl_Group::current(NULL);
	MidiRouteDialog dialog(*device, *found->second->m_Device, host->m_CycleLock);
	Fl_Group::current(previous);
	dialog.show();
	while (dialog.shown())
		Fl::wait();
}

void SynthModular::cb_SubPatchSettings(Fl_Widget *, void *data)
{
	Fl_DeviceGUI *device = static_cast<Fl_DeviceGUI *>(data);
	Fl_Canvas *canvas = dynamic_cast<Fl_Canvas *>(device->parent());
	if (!canvas)
		return;

	canvas->ShowPage(device->GetID());
	SynthModular *host = static_cast<SynthModular *>(canvas->user_data());
	host->cb_AboutPatch_i(NULL, host);
}

void SynthModular::cb_PageShown(Fl_Widget *o, void *v)
{
	SynthModular *synth = (SynthModular *)v;
	if (synth->m_BindPage >= 0 && synth->m_BindPage != synth->m_Canvas->Page())
		synth->StopMidiPick();
	const bool inside = synth->m_Canvas->Page() != -1;

	for (size_t i = 0; i < synth->m_DeviceVec.size(); ++i)
	{
		Fl_Button *button = synth->m_DeviceVec[i];
		if (RootOnlyDevice(*static_cast<int *>(button->user_data())))
		{
			if (inside)
				button->deactivate();
			else
				button->activate();
			synth->MenuEnable(button->tooltip(), !inside);
			synth->m_Canvas->EnablePlugin(*static_cast<int *>(button->user_data()), !inside);
		}
	}

	if (synth->m_Drawer)
		synth->m_Drawer->Refresh();
}

void SynthModular::AddComment(int n)
{
	//cerr<<"Adding "<<m_NextID<<endl;
	DeviceWin* temp = NewComment(n, m_CanvasScroll->x()+50, m_CanvasScroll->y()+50);
	if (temp)
	{
		int ID=m_NextID++;
		//cerr<<"adding comment "<<ID<<endl;
		temp->m_DeviceGUI->SetID(ID);
		m_DeviceWinMap[ID]=temp;
		m_Canvas->SetPageOf(ID, m_Canvas->Page());
	}
}

//////////////////////////////////////////////////////////

void SynthModular::cb_ChangeBufferAndSampleRate_i(long int NewBufferSize, long int NewSamplerate)
{
	if (NewBufferSize > 0 && NewBufferSize <= 65536 && NewSamplerate >= 8000 && NewSamplerate <= 384000)
	{
		m_DriverFrames = NewBufferSize;
		m_DriverRate = NewSamplerate;
	}
}

void SynthModular::ApplyEngineSettings()
{
	m_SavedFrames = SpiralInfo::BUFSIZE > 0 && SpiralInfo::BUFSIZE <= 65536 ? SpiralInfo::BUFSIZE : 512;
	m_SavedRate = SpiralInfo::SAMPLERATE >= 8000 && SpiralInfo::SAMPLERATE <= 384000 ? SpiralInfo::SAMPLERATE : 44100;
	m_FollowFormat = SpiralInfo::FOLLOW_AUDIO_FORMAT;
	m_FollowTransport = SpiralInfo::JACK_TRANSPORT;
#ifdef HAVE_JACK_CLIENT
	JackPlugin::SetCreationDefaults(SpiralInfo::JACK_SENDS, SpiralInfo::JACK_RETURNS, SpiralInfo::JACK_ATTACH);
#endif
	m_AppliedMidiBackend = SpiralInfo::MIDIBACKEND;
}

void SynthModular::UpdateHostInfo()
{
	pthread_mutex_lock(&m_CycleLock);
	AudioTransportHub::Get()->SetDestinationDefaults(SpiralInfo::AUDIO_DESTINATIONS);
	const bool sameDevices =
		m_Info.AUDIOCLIENT == SpiralInfo::AUDIOCLIENT && m_Info.OUTPUTFILE == SpiralInfo::OUTPUTFILE
		&&
		m_Info.FRAGSIZE == SpiralInfo::FRAGSIZE && m_Info.FRAGCOUNT == SpiralInfo::FRAGCOUNT &&
		m_Info.MIDIFILE == SpiralInfo::MIDIFILE && m_AppliedMidiBackend == SpiralInfo::MIDIBACKEND
		&& m_Info.POLY == SpiralInfo::POLY;
	if (sameDevices)
		ApplyEngineSettings();
	pthread_mutex_unlock(&m_CycleLock);
	if (sameDevices)
		return;

	/* Pause Audio */
	FreezeAll();

	/* update the settings */
	ApplyEngineSettings();
	m_Info.BUFSIZE = m_SavedFrames;
	m_Info.SAMPLERATE = m_SavedRate;
	if (m_Info.AUDIOCLIENT == SpiralInfo::AUDIOCLIENT && m_Info.OUTPUTFILE == SpiralInfo::OUTPUTFILE)
		AudioTransportHub::Get()->EngineFormat(m_FollowFormat, m_Info.BUFSIZE, m_Info.SAMPLERATE);

	/* obsolete - REMOVE SOON  */
	m_Info.FRAGSIZE   = SpiralInfo::FRAGSIZE;
	m_Info.FRAGCOUNT  = SpiralInfo::FRAGCOUNT;
	m_Info.OUTPUTFILE = SpiralInfo::OUTPUTFILE;
	m_Info.AUDIOCLIENT = SpiralInfo::AUDIOCLIENT;
	m_Info.MIDIFILE   = SpiralInfo::MIDIFILE;
	m_Info.POLY       = SpiralInfo::POLY;
	Spiral::Core::MidiDevice::SetDeviceName(SpiralInfo::MIDIFILE);
	Spiral::Core::MidiDevice::SetBackendName(SpiralInfo::MIDIBACKEND);

	m_ResetingAudioThread = true;
	ThawAll();
}

//////////////////////////////////////////////////////////

// The view options live in SpiralInfo, so this reads them rather than taking
// arguments: the options panel sets them and calls here, and CreateMainWindow
// calls here once with the defaults in place.
void SynthModular::ApplyViewOptions()
{
	// The strip is chrome like the toolbar. On macOS the system menu bar has
	// the same menu whether it is shown or not, which is why it starts hidden
	// there; everywhere else it is the only menu and stays up.
	if (m_MainMenu)
	{
		if (SpiralInfo::SHOWMENUBAR)
			m_MainMenu->show();
		else
			m_MainMenu->hide();
	}

	LayoutChrome();

	if (m_Canvas)
		m_Canvas->redraw();
}

// Both bars get the entry. Fl_Sys_Menu_Bar hides Fl_Menu_'s add() rather than
// overriding it, so each call has to reach the concrete type for the macOS
// menu to be updated.
void SynthModular::MenuAdd(const string &path, Fl_Callback *cb, void *data, int flags)
{
	if (m_MainMenu)
		m_MainMenu->add(path.c_str(), 0, cb, data, flags);

	if (m_SysMenu)
		m_SysMenu->add(path.c_str(), 0, cb, data, flags);
}

// remove() and replace() are hidden in the same way add() is, so the two
// sweeps below are written once over the concrete bar.

template<class Bar> static void RemovePlaceholders(Bar *bar)
{
	bool found;
	int item;

	do
	{
		found = false;

		for (item = 0; item < bar->size(); item++)
		{
			if (bar->text (item) != NULL)
			{
				found = (strcmp ("dummy", bar->text (item)) == 0);
				if (found)
					break;
			}
		}

		if (found)
			bar->remove (item);
	} while (found);
}

template<class Bar> static void RelabelItem(
		Bar *bar,
		const string &oldLabel,
		const string &newLabel
	)
{
	for (int item = 0; item < bar->size(); item++)
	{
		if (bar->text (item) != NULL && oldLabel == bar->text (item))
		{
			bar->replace (item, newLabel.c_str());

			break;
		}
	}
}

// Fl_Sys_Menu_Bar tracks the Mac menu through mode(), so the flag goes
// through the bar rather than straight onto the item.
template<class Bar> static void EnableItem(Bar *bar, const string &label, bool on)
{
	for (int item = 0; item < bar->size(); item++)
	{
		if (bar->text (item) != NULL && label == bar->text (item))
		{
			const int flags = bar->mode (item);
			bar->mode (item, on ? (flags & ~FL_MENU_INACTIVE)
			                    : (flags | FL_MENU_INACTIVE));

			break;
		}
	}
}

void SynthModular::MenuEnable(const string &label, bool on)
{
	if (m_MainMenu)
		EnableItem(m_MainMenu, label, on);

	if (m_SysMenu)
		EnableItem(m_SysMenu, label, on);
}

// Cut, copy and delete need a selection, paste needs something copied, and
// browsing save points needs a project that has some. The canvas already
// greys these on its own right click menu; the menu bar said nothing.
void SynthModular::RefreshMenuState()
{
	if (!m_Canvas)
		return;

	const bool selection = m_Canvas->HaveSelection();
	const bool paste = m_Canvas->CanPaste();
	const bool points = m_SavePointCount > 0;
	const bool package = Spiral::File::Project::PathLooksLikePackage(m_FilePath);

	if (m_MenuStateKnown && selection == m_MenuSelection &&
	    paste == m_MenuPaste && points == m_MenuSavePoints &&
	    package == m_MenuPackage)
		return;

	m_MenuStateKnown = true;
	m_MenuSelection = selection;
	m_MenuPaste = paste;
	m_MenuSavePoints = points;
	m_MenuPackage = package;

	MenuEnable("Cut", selection);
	MenuEnable("Copy", selection);
	MenuEnable("Delete", selection);
	MenuEnable("Paste", paste);
	MenuEnable("Paste as Subpatch", paste);
	MenuEnable("Save Points", points);
	MenuEnable("Import as Branch", package);
}

// The placeholders held the Plugins menu's position until the plugins arrived.
void SynthModular::MenuDropPlaceholders()
{
	if (m_MainMenu)
		RemovePlaceholders(m_MainMenu);

	if (m_SysMenu)
		RemovePlaceholders(m_SysMenu);
}

// Play and Pause are the same menu entry under two names.
void SynthModular::MenuRelabel(const string &oldLabel, const string &newLabel)
{
	if (m_MainMenu)
		RelabelItem(m_MainMenu, oldLabel, newLabel);

	if (m_SysMenu)
		RelabelItem(m_SysMenu, oldLabel, newLabel);
}

// Hiding the strip is not enough on its own: the row it occupied would stay
// empty, so the toolbar and the canvas move up into it. The window's own
// resizing still belongs to FLTK, which is why only the offsets are set here.
void SynthModular::LayoutChrome()
{
	if (!m_MainMenu || !m_Topbar || !m_CanvasScroll || !m_TopWindow)
		return;

	const int MenuHeight = m_MainMenu->visible() ? m_MainMenu->h() : 0;
	const int ChromeHeight = MenuHeight + m_Topbar->h();

	// Both bars were built at the startup width and never resized, so the
	// window's resizable (the canvas) took every extra pixel and the chrome
	// stayed as wide as the window first opened. The strip stopped short of
	// the right edge and the plugin tabs kept their original width however
	// much room there was for more of them.
	m_MainMenu->resize(0, 0, m_TopWindow->w(), m_MainMenu->h());
	m_Topbar->resize(0, MenuHeight, m_TopWindow->w(), m_Topbar->h());

	// The tab group takes what the fixed toolbar widgets leave. Fl_Pack
	// would hand its spare width to its resizable child, but it settles
	// that in draw(), so a window that has been laid out and not yet drawn
	// would disagree with one that has. Sizing it here makes the layout the
	// same either way, which is the point of doing this by hand.
	if (m_GroupTab)
	{
		int Fixed = 0;

		for (int i = 0; i < m_Topbar->children(); ++i)
			if (m_Topbar->child(i) != m_GroupTab)
				Fixed += m_Topbar->child(i)->w();

		const int TabWidth = m_TopWindow->w() - Fixed;

		if (TabWidth > 0)
			m_GroupTab->size(TabWidth, m_GroupTab->h());
	}

	// The drawer is chrome at the right edge, as wide as its rail or its
	// open panel; the canvas scroll takes the rest.
	const int DrawerWidth = m_Drawer ? m_Drawer->CurrentWidth() : 0;
	const int CrumbHeight = m_Breadcrumb ? m_Breadcrumb->h() : 0;
	if (m_Drawer)
		m_Drawer->resize(m_TopWindow->w() - DrawerWidth, ChromeHeight,
		                 DrawerWidth, m_TopWindow->h() - ChromeHeight);

	m_CanvasScroll->resize(0, ChromeHeight, m_TopWindow->w() - DrawerWidth,
	                       m_TopWindow->h() - ChromeHeight - CrumbHeight);

	const int RowWidth = m_TopWindow->w() - DrawerWidth;
	if (m_Breadcrumb)
		m_Breadcrumb->resize(0, m_TopWindow->h() - CrumbHeight, RowWidth - StatusWidth, CrumbHeight);
	if (m_Status)
		m_Status->resize(RowWidth - StatusWidth, m_TopWindow->h() - CrumbHeight, StatusWidth, CrumbHeight);

	m_TopWindow->redraw();
}

// called when a callback output plugin wants to run the audio thread
void SynthModular::cb_Update(void* o, bool mode)
{
	m_CallbackUpdateMode=mode;
	((SynthModular*)o)->Update();
}

//////////////////////////////////////////////////////////

bool SynthModular::InsertGainAmp(int sourceID, int port, float gain, bool select)
{
	if (m_NextID == INT_MAX)
		return false;

	Fl_DeviceGUI *source = m_DeviceWinMap[sourceID]->m_DeviceGUI;
	int x = source->x() + source->w() + 24;
	int y = source->y();
	DeviceWin *amp = NewDeviceWin(9, x, y);

	if (!amp || dynamic_cast<UnavailablePlugin *>(amp->m_Device))
		return false;

	const int id = m_NextID++;
	Fl_DeviceGUI *gui = amp->m_DeviceGUI;
	gui->SetID(id);
	amp->m_Device->SetUpdateInfoCallback(id, cb_UpdatePluginInfo);
	m_DeviceWinMap[id] = amp;
	Spiral::Core::Description state;
	ostringstream value;
	value << setprecision(9) << gain;
	state.Value(1).Value(value.str()).Value(0);
	Spiral::Core::Description::Reader values(state);
	amp->m_Device->Apply(values);
	if (values.Failed())
		return false;

	amp->m_Device->GetChannelHandler()->FlushChannels();
	if (gui->GetPluginWindow())
		static_cast<SpiralPluginGUI*>(gui->GetPluginWindow())->UpdateValues(amp->m_Device);
	gui->Minimise();

	vector<pair<int, int> > occupied;
	for (map<int, DeviceWin*>::const_iterator it = m_DeviceWinMap.begin(); it != m_DeviceWinMap.end(); ++it)
	{
		Fl_DeviceGUI *other = it->second->m_DeviceGUI;
		if (other != gui && x + gui->w() + 8 > other->x() && x < other->x() + other->w() + 8)
			occupied.push_back(make_pair(other->y(), other->y() + other->h() + 8));
	}

	sort(occupied.begin(), occupied.end());
	for (size_t i = 0; i < occupied.size() && y + gui->h() + 8 > occupied[i].first; ++i)
		y = std::max(y, occupied[i].second);
	gui->position(x, y);
	if (select)
		Fl_Canvas::AppendSelection(id, m_Canvas);
	m_Canvas->NoteLoadedAmp(sourceID, port, id);

	return true;
}

iostream &SynthModular::StreamPatchIn(iostream &s, bool merge, const string &sidecars, bool batch,
                                    const Spiral::Core::PositionalReader *preflight, bool asSubPatch)
{
	// Paste and merge also publish devices into the live map before Apply
	// finishes. Keep channel updates out until loaded INPUT buffers agree.
	FreezeAll();

	string dummy,dummy2;
	int ver;

	// The file as text, for the contract to find each device's state in.
	// Pasting reads the same text from what was copied.
	string text;

	{
		streampos here = s.tellg();
		text.assign(istreambuf_iterator<char>(s), istreambuf_iterator<char>());
		s.clear();
		s.seekg(here);
	}

	{
		string name, type;
		s >> name >> type >> dummy >> ver;
		if (name != "SpiralSynthModular" || type != "File" || dummy != "Ver")
			s.setstate(std::ios::failbit);

		if (!s || ver < 1 || ver>FILE_VERSION)
		{
			SpiralInfo::Alert("Bad file, or more recent version.");
			s.setstate(std::ios::failbit);
			ThawAll();
			return s;
		}

		if (ver>2)
		{
			int MainWinX,MainWinY,MainWinW,MainWinH;
			int EditWinX,EditWinY,EditWinW,EditWinH;

			s>>MainWinX>>MainWinY>>MainWinW>>MainWinH;
			s>>EditWinX>>EditWinY>>EditWinW>>EditWinH;

			//o.m_MainWindow->resize(MainWinX,MainWinY,MainWinW,MainWinH);
			//o.m_EditorWindow->resize(EditWinX,EditWinY,EditWinW,EditWinH);
		}

	}

	const string files = sidecars.empty() ?
		(merge ? m_MergeFilePath : m_FilePath) + "_files/" : sidecars;
	const bool sharedSampler = ver == 4 && preflight && LegacySamplerFiles(*preflight, files);

	//wether pasting or merging we need to clear the current
	//selection so we can replace it with the new devices
	if (merge)
	{
		m_Copied.m_DeviceIds.clear();
		Fl_Canvas::ClearSelection(m_Canvas);
	}

	m_Canvas->ClearLoadedOutputPorts();

	GainOutputs gains;
	int Num;

	{
		s>>dummy>>Num;
		if (!s || Num < 0 || (batch && dummy != "SectionList"))
		{
			s.setstate(std::ios::failbit);
			ThawAll();
			return s;
		}
	}

	for(int n=0; n<Num; n++)
	{
		#ifdef DEBUG_STREAM
		cerr<<"Loading Device "<<n<<endl;
		#endif

		int ID, PluginID, x, y;
		int ps = 0, px = 0, py = 0;

		const std::streampos here = s.tellg();

		s>>dummy; // "Device"

		if (dummy != "Device")
		{
			cerr << "SSM: The file counts " << Num << " devices and holds " << n << ".\n";
			s.clear();
			s.seekg(here);

			break;
		}

		s>>ID;
		s>>dummy2; // "Plugin"
		s>>PluginID;
		s>>x>>y;
		if (!s || ID == INT_MAX || (batch && (dummy != "Device" || dummy2 != "Plugin")))
			s.setstate(std::ios::failbit);
		if (!s)
			break;

		x += m_Canvas->PatchOriginX();
		y += m_Canvas->PatchOriginY();

		string Name;

		if (ver>3)
		{
			long length;
			char separator;
			if (!(s >> length) || length < 0 || !s.get(separator) ||
			    !isspace(static_cast<unsigned char>(separator)) || s.tellg() < 0 ||
			    static_cast<size_t>(s.tellg()) > text.size() ||
			    static_cast<unsigned long>(length) > text.size() - static_cast<size_t>(s.tellg()))
			{
				s.setstate(std::ios::failbit);
				break;
			}

			Name.resize(length);
			if (length)
				s.read(&Name[0], length);
		}

		#ifdef DEBUG_STREAM
		cerr<<dummy<<" "<<ID<<" "<<dummy2<<" "<<PluginID<<" "<<x<<" "<<y<<endl;
		#endif

		if (ver>1) s>>ps>>px>>py;
		if (!s)
			break;

		//if we are merging a patch or pasting we will change duplicate ID's
		if (!merge)
		{
			// Check we're not duplicating an ID
			if (m_DeviceWinMap.find(ID)!=m_DeviceWinMap.end())
			{
				SpiralInfo::Alert("Duplicate device ID found in file - aborting load");
				s.setstate(std::ios::failbit);
				ThawAll();

				return s;
			}
		}

		if (PluginID==COMMENT_ID)
		{
			Spiral::Core::Description comment;
			size_t consumed = 0;
			const size_t at = s.tellg();
			string error;

			if (!ContractReader() || !ContractReader()->ReadState(PluginID, text, at, comment, consumed, error)
			    || comment.Values().size() != 3)
			{
				SpiralInfo::Alert("Cannot read positional comment: " + error);
				s.setstate(ios::failbit);
				ThawAll();
				return s;
			}
			s.seekg(at + consumed);
			DeviceWin* temp = NewComment(PluginID, x, y);

			if (temp)
			{
				if (merge)
				{
					m_Copied.m_DeviceIds[ID] = m_NextID++;

					ID = m_Copied.m_DeviceIds[ID];
				}

				temp->m_DeviceGUI->SetID(ID);
				m_DeviceWinMap[ID]=temp;
				if (merge)
					m_Canvas->SetPageOf(ID, m_Canvas->Page());
				((Fl_CommentGUI*)temp->m_DeviceGUI)->SetComment(comment.Values()[2]);

				if (merge)
					Fl_Canvas::AppendSelection(ID, m_Canvas);
				else if (m_NextID<=ID) m_NextID=ID+1;
			}
		}
		else
		{
			std::vector<long> outputPorts;
			Spiral::Core::Description state;
			if (!ReadDeviceState(s, text, PluginID, state, outputPorts))
			{
				s.setstate(std::ios::failbit);
				ThawAll();
				return s;
			}

			const int loadID = LoadAs(PluginID);
			if (merge && (asSubPatch || m_Canvas->Page() != -1) && RootOnlyDevice(loadID))
				continue;

			bool unavailable = false;
			if (PluginID == Spiral::Core::EventMapImport::Sequencer)
			{
				Spiral::Core::Description roll;
				if (Spiral::Core::DeviceClassRegistry::Get()->Find(loadID) &&
				    Spiral::Core::EventMapImport::Convert(state, roll))
					state = roll;
				else
					unavailable = true;
			}

			DeviceWin *temp = NewDeviceWin(loadID, x, y, unavailable);
			if (temp)
			{
				int oldID=ID;

				if (merge)
				{
					m_Copied.m_DeviceIds[ID] = m_NextID++;

					ID = m_Copied.m_DeviceIds[ID];
				}

				temp->m_DeviceGUI->SetID(ID);

				if (UnavailablePlugin *missingDevice = dynamic_cast<UnavailablePlugin*>(temp->m_Device))
				{
					missingDevice->SetSavedName(Name);
					string label = Name.empty() ? string("Plugin") : Name;
					temp->m_DeviceGUI->SetName(label + " (unavailable)");
					cerr << "SSM: Missing plugin " << label << " (" << PluginID
						<< "); preserving its state and wires.\n";
				}
				else if (ver > 3)
				{
					const bool placeholder = Name == "Unavailable" && ps == 0 && px == 0 && py == 0;
					if (!placeholder)
						temp->m_DeviceGUI->SetName(Name);
				}

				temp->m_Device->SetUpdateInfoCallback(ID,cb_UpdatePluginInfo);
				m_DeviceWinMap[ID]=temp;
				if (merge)
					m_Canvas->SetPageOf(ID, m_Canvas->Page());

				const bool legacyFiles = sharedSampler && PluginID == 32 && state.Version() == 3;
				temp->m_Device->Migrate(state);
				Spiral::Core::Description::Reader values(state);
				temp->m_Device->Apply(values);
				if (values.Failed() && (batch || PluginID == 17 || PluginID == 33))
				{
					s.setstate(std::ios::failbit);
					ThawAll();

					return s;
				}
#ifdef HAVE_LADSPA
				LADSPAPlugin *effect = dynamic_cast<LADSPAPlugin*>(temp->m_Device);

				if (effect && effect->HasEffect() && effect->LegacyGain() != 1.0f)
					gains.insert(make_pair(ID, set<int>()));
#endif
				if (ver < 4 && PluginID == 2 && outputPorts.empty())
				{
					const int outputs = temp->m_Device->GetPluginInfo().NumOutputs;
					if (outputs > 6)
						for (int port = 0; port < outputs - 1; ++port)
							outputPorts.push_back(port < 5 ? port : port + 1);
				}

				m_Canvas->NoteLoadedOutputPorts(merge ? oldID : ID, outputPorts);

				const int filesID = legacyFiles ? 32 : (merge ? oldID : -1);
				temp->m_Device->LoadExternalFiles(files, filesID);

				// Loaded INPUT values must survive the first tick even without an editor.
				m_DeviceWinMap[ID]->m_Device->GetChannelHandler()->FlushChannels();

				if ((ver>1) && m_DeviceWinMap[ID]->m_DeviceGUI->GetPluginWindow())
				{
					// set the GUI up with the loaded values
					// looks messy, but if we do it here, the plugin and it's gui can remain
					// totally seperated.
					if (SpiralPluginGUI *gui = dynamic_cast<SpiralPluginGUI *>(
							m_DeviceWinMap[ID]->m_DeviceGUI->GetPluginWindow()))
						gui->UpdateValues(m_DeviceWinMap[ID]->m_Device);

					// position the plugin window in the main window
					//m_DeviceWinMap[ID]->m_DeviceGUI->GetPluginWindow()->position(px,py);

					if (ps)
					{
						m_DeviceWinMap[ID]->m_DeviceGUI->Maximise();
						// reposition after maximise
						m_DeviceWinMap[ID]->m_DeviceGUI->position(x,y);
					}
					else
						m_DeviceWinMap[ID]->m_DeviceGUI->Minimise();

					if (merge)
						Fl_Canvas::AppendSelection(ID, m_Canvas);
				}
				else if (merge)
					Fl_Canvas::AppendSelection(ID, m_Canvas);

				if (!merge)
					if (m_NextID<=ID) m_NextID=ID+1;
			}
			else
			{
				SpiralInfo::Alert("Error in stream, can't really recover data from here on.");
				s.setstate(std::ios::failbit);
				ThawAll();

				return s;
			}
		}
	}

	if (!s)
	{
		ThawAll();
		return s;
	}

	PrepareLoadedWires(s, merge, m_DeviceWinMap, m_Copied.m_DeviceIds, m_Canvas, gains);

#ifdef HAVE_LADSPA
	for (GainOutputs::const_iterator g = gains.begin(); g != gains.end(); ++g)
	{
		if (g->second.empty())
			continue;

		DeviceWin *source = m_DeviceWinMap[g->first];
		long amp = ContractReader()->LoadGainAs(source->m_PluginID);
		if (amp != 9 || !Spiral::Core::DeviceClassRegistry::Get()->Find(amp))
			continue;

		LADSPAPlugin *effect = static_cast<LADSPAPlugin*>(source->m_Device);
		for (set<int>::const_iterator port = g->second.begin(); port != g->second.end(); ++port)
		{
			if (!InsertGainAmp(g->first, *port, effect->LegacyGain(), merge))
			{
				s.setstate(std::ios::failbit);
				ThawAll();
				return s;
			}
		}

		effect->GainTransferred();
	}
#endif

	if (!merge)
	{
		s>>*m_Canvas;
		// The devices are wherever the file says, which is where the view
		// happened to be when it was saved. Bring the patch into sight.
		m_Canvas->CenterPatch();
	}
	else
		m_Canvas->StreamSelectionWiresIn(s, m_Copied.m_DeviceIds, merge);

	ThawAll();

	return s;
}

iostream &operator>>(iostream &s, SynthModular &o)
{
	return o.StreamPatchIn(s, false);
}

//////////////////////////////////////////////////////////

static void DescribeDeviceState(DeviceWin &win, Spiral::Core::DeviceDescription &device)
{
	Fl_DeviceGUI *view = win.m_DeviceGUI;
	const DeviceGUIInfo *info = view->GetInfo();

	for (int direction = 0; direction < 2; ++direction)
	{
		const bool input = direction == 0;
		for (int k = 0; k < (input ? info->NumInputs : info->NumOutputs); ++k)
		{
			const int type = view->GetPortType(input ? k : info->NumInputs + k);
			const size_t at = input ? k : info->NumInputs + k;
			const string name = at < info->PortTips.size() ? info->PortTips[at] : string();
			(input ? device.Inputs : device.Outputs).push_back(Spiral::Core::PortName(name,
				type == Sample::EVENT ? "MusicalEventPort" :
				type == Sample::CONTROL ? "ControlPort" : "AudioPort"));
		}
	}

	Spiral::Core::Description described;
	win.m_Device->Describe(described);

#ifdef HAVE_LADSPA
	if (LADSPAPlugin *effect = dynamic_cast<LADSPAPlugin *>(win.m_Device))
	{
		if (const LADSPA_Descriptor *plugin = effect->EffectDescriptor())
		{
			if (plugin->Label)
				device.Values["effect.Label"] = plugin->Label;
			if (plugin->Name)
				device.Values["effect.Name"] = plugin->Name;
			if (plugin->Maker)
				device.Values["effect.Maker"] = plugin->Maker;
		}
	}
#endif

	Spiral::File::PatchFile::Properties(described, device);
}

static void RetainMigratedFields(Spiral::Core::DeviceDescription &file, const Spiral::Core::Description &state,
                                 const Spiral::Core::DeviceDescription &local)
{
	using namespace Spiral::Core;
	file.SetValue("version", local.Value("version"));

	for (size_t i = 0; i < local.Properties.size(); ++i)
	{
		const PropertyDescription &field = local.Properties[i];
		const int index = state.Field(i + 1, field.Name);

		if (index < 0 || (!state.Named() && i >= file.Properties.size()))
			continue;

		PropertyDescription *saved = state.Named() ? file.FindProperty(state.Keys()[index])
		                                          : &file.Properties[i];
		if (saved)
		{
			saved->Name = field.Name;
			saved->Type = field.Type;
			saved->PropertyClassName = field.PropertyClassName;
			saved->SetValue(state.Values()[index]);
		}
	}
}

static void UpgradePortLabels(int id, vector<Spiral::Core::PortName> &saved,
                              const vector<Spiral::Core::PortName> &current)
{
	if (saved.size() != current.size())
		return;

	for (size_t i = 0; i < saved.size(); ++i)
	{
		const string &name = current[i].Name;
		string &old = saved[i].Name;
		if (name == old || saved[i].Type != current[i].Type)
			continue;

		if (id == 8)
		{
			if ((old == "Output Left" && name == "Output left") ||
			    (old == "Output Right" && name == "Output right"))
				old = name;
			else if (name.find("Input ") == 0 || name.find("Pan CV ") == 0)
			{
				const size_t count = saved.size() / 2;
				char label[32];

				if (count == 0)
					continue;

				snprintf(label, sizeof label, "%s %u", i < count ? "Input" : "Pan CV", unsigned(i % count + 1));
				if (old == label)
					old = name;
			}
		}
		else if (id == 6 || id == 50 || id == 125 || id == 126)
		{
			if ((old == "Input" && name == "In") || (old == "Output" && name == "Out") ||
			    (name.find("In ") == 0 && old == "Input" + name.substr(2)) ||
			    (name.find("Out ") == 0 && old == "Output" + name.substr(3)))
				old = name;
		}
	}
}

static bool RetainPortOrder(const vector<Spiral::Core::PortName> &saved,
	const vector<Spiral::Core::PortName> &current)
{
	if (saved.empty() || saved == current)
		return false;

	if (saved.size() != current.size())
		return true;

	std::multiset<string> before, after;
	for (size_t i = 0; i < saved.size(); ++i)
	{
		before.insert(saved[i].Name);
		after.insert(current[i].Name);
	}

	return before != after;
}

static void NormalizeNamedRevision(int id, Spiral::Core::DeviceDescription &device)
{
	if (device.Value("version").empty() || device.Value("version") == "0")
	{
		if (id == 1 && device.FindProperty("SELECTED MONITOR VOICE"))
			device.SetValue("version", "1");
		else if (id == 40)
			device.SetValue("version", "2");
	}

	if (id == 8 && device.Value("version") == "1" && device.FindProperty("CHANNELS"))
		device.SetValue("version", "2");
}

static void RetainImportedState(const DeviceWin::ImportedState &imported, Spiral::Core::DeviceDescription &device)
{
	using namespace Spiral::Core;
	const bool liveEffect = device.Values.count("effect.Label") != 0;
	if (!liveEffect && device.Inputs == imported.Local.Inputs && RetainPortOrder(imported.File.Inputs, device.Inputs))
		device.Inputs = imported.File.Inputs;
	if (!liveEffect && device.Outputs == imported.Local.Outputs
		&& RetainPortOrder(imported.File.Outputs, device.Outputs))
		device.Outputs = imported.File.Outputs;

	if (!liveEffect && imported.File.HasValue("effect.ID"))
	{
		const PropertyDescription *current = device.FindProperty("UNIQUE ID");
		if (current && current->Value() == imported.File.Value("effect.ID"))
			for (map<string, string>::const_iterator i = imported.File.Values.begin();
				i != imported.File.Values.end(); ++i)
				if (i->first.compare(0, 7, "effect.") == 0)
					device.Values[i->first] = i->second;
	}

	if (imported.File.HasValue("version"))
		device.SetValue("version", imported.File.Value("version"));
	else
		device.Values.erase("version");
	if (device.Properties == imported.Local.Properties)
	{
		device.Properties = imported.File.Properties;
		return;
	}

	vector<PropertyDescription> edited;
	edited.swap(device.Properties);
	device.Properties = imported.File.Properties;
	std::set<string> present;

	for (size_t i = 0; i < edited.size(); ++i)
	{
		present.insert(edited[i].Name);
		const PropertyDescription *initial = imported.Local.FindProperty(edited[i].Name);

		if (initial && *initial == edited[i])
			continue;

		PropertyDescription *field = device.FindProperty(edited[i].Name);
		if (field)
			*field = edited[i];
		else
			device.Properties.push_back(edited[i]);
	}

	for (size_t i = device.Properties.size(); i-- > 0; )
	{
		const string &name = device.Properties[i].Name;
		if (!present.count(name) && imported.Local.FindProperty(name))
			device.Properties.erase(device.Properties.begin() + i);
	}
}

static bool PropertyNameLess(const Spiral::Core::PropertyDescription &a, const Spiral::Core::PropertyDescription &b)
{
	return a.Name < b.Name;
}

static string BindPath(const Spiral::Core::PatchDescription &inner, Fl_Canvas &canvas, int id, bool input, int port)
{
	char text[64];
	snprintf(text, sizeof text, "%d", id);
	const Spiral::Core::DeviceDescription *child = inner.FindDevice(text);
	if (child)
		port = child->FilePort(input, port, canvas.PortName(id, input, port));
	snprintf(text, sizeof text, "%s/%d/%s/%d", canvas.IsBox(id) ? "SubPatch" : "Device", id,
		input ? "Input" : "Output", port);

	return text;
}

bool DescribePage(
		Spiral::Core::PatchDescription &patch,
		SynthModular &o,
		const string &sidecars,
		int page,
		bool &external,
		const std::set<int> *only
	)
{
	std::set<string> described;

	for (
			map<int,DeviceWin*>::iterator i = o.m_DeviceWinMap.begin();
			i != o.m_DeviceWinMap.end();
			i++
		)
	{
		if (!i->second->m_DeviceGUI)
			continue;

		if (o.m_Canvas->PageOf(i->first) != page)
			continue;

		if (only && !only->count(i->first))
			continue;

		const bool box = o.m_Canvas->IsBox(i->first);

		if (!i->second->m_Device && i->second->m_PluginID != COMMENT_ID)
			continue;

		char text[32];
		Spiral::Core::ObjectDescription &object = patch.AddObject();

		snprintf(text, sizeof text, "%d", i->second->m_DeviceGUI->x() - o.m_Canvas->PatchOriginX());
		object.SetValue("x", text);
		snprintf(text, sizeof text, "%d", i->second->m_DeviceGUI->y() - o.m_Canvas->PatchOriginY());
		object.SetValue("y", text);
		object.SetValue("collapsed", i->second->m_DeviceGUI->GetPluginWindow()
			&& !i->second->m_DeviceGUI->GetPluginWindow()->visible() ? "true" : "false");

		if (i->second->m_PluginID == COMMENT_ID)
		{
			Fl_CommentGUI *comment = static_cast<Fl_CommentGUI *>(i->second->m_DeviceGUI);
			object.SetValue("text", comment->GetComment());
			object.SetValue("patch_id", comment->PatchID());

			continue;
		}

		Spiral::Core::DeviceDescription &device = object.AddDevice();
		snprintf(text, sizeof text, "%d", i->first);
		device.SetValue("patch_id", text);
		described.insert(text);

		if (box)
		{
			object.SetValue("text", i->second->m_DeviceGUI->GetName());
			device.SetValue("name", "SubPatch");
			if (!DescribePage(device.MakeSubPatch(), o, sidecars, i->first, external, NULL))
				return false;

			if (const SubPatchDevice *described = o.m_Canvas->Box(i->first))
			{
				device.Config = described->Config();
				device.Inner()->Document = described->Document;
				device.Inner()->Voices = described->DocumentVoices;
				device.Inner()->Panel = described->Panel;

				for (int input = 1; input >= 0; --input)
				{
					const vector<BoundaryPort> &ports = input ? described->Inputs : described->Outputs;

					for (size_t k = 0; k < ports.size(); ++k)
					{
						(input ? device.Inputs : device.Outputs)
							.push_back(Spiral::Core::PortName(ports[k].Name, ports[k].Type));

						if (ports[k].InnerID >= 0)
							device.Binds.push_back(Spiral::Core::PortBind(input != 0, (unsigned)k,
								BindPath(*device.Inner(), *o.m_Canvas, ports[k].InnerID, input != 0,
									ports[k].InnerPort)));
					}
				}
			}

			continue;
		}

		UnavailablePlugin *missing = dynamic_cast<UnavailablePlugin *>(i->second->m_Device);
		const string title = missing ? missing->SavedName() : i->second->m_DeviceGUI->GetName();
		object.SetValue("text", title);
		snprintf(text, sizeof text, "%d", i->second->m_PluginID);
		device.SetValue("id", text);
		device.SetValue("name", missing ? title : i->second->m_Device->GetPluginInfo().Name);

		if (Spiral::Panels::PanelWindow *window =
				dynamic_cast<Spiral::Panels::PanelWindow *>(i->second->m_DeviceGUI->GetPluginWindow()))
			window->SaveState(object.State);

		if (missing && missing->Definition().HasValue("id"))
		{
			const string id = device.Value("patch_id");
			missing->SavePresentation(object);
			device = missing->Definition();
			device.SetValue("patch_id", id);
			continue;
		}

		DescribeDeviceState(*i->second, device);
		if (i->second->Imported.get())
			RetainImportedState(*i->second->Imported, device);
		NormalizeNamedRevision(i->second->m_PluginID, device);
		if (i->second->m_PluginID == 21 && device.FindProperty("LINES"))
			std::stable_sort(device.Properties.begin(), device.Properties.end(), PropertyNameLess);

		// save external files
		if (!sidecars.empty())
		{
			if (i->second->m_Device->SaveExternalFiles(sidecars))
				external = true;
			else if (i->second->m_PluginID == 26 || i->second->m_PluginID == 32)
				return false;
		}
	}

	::Describe(patch, *o.m_Canvas, page);

	for (size_t w = patch.Wires.size(); only && w-- > 0; )
		if (!described.count(patch.Wires[w].FromDevice) || !described.count(patch.Wires[w].ToDevice))
			patch.Wires.erase(patch.Wires.begin() + w);
	return true;
}

static void RestoreFileIDs(Spiral::Core::PatchDescription &patch, const map<string, string> &ids)
{
	using namespace Spiral::Core;
	for (size_t o = 0; o < patch.Objects.size(); ++o)
	{
		for (size_t d = 0; d < patch.Objects[o].Devices.size(); ++d)
		{
			DeviceDescription &device = patch.Objects[o].Devices[d];
			const string runtime = device.Value("patch_id");
			map<string, string>::const_iterator saved = ids.find(runtime);
			if (saved != ids.end())
			{
				device.SetValue("sidecar_id", runtime);
				device.SetValue("patch_id", saved->second);
			}

			if (!device.Inner())
				continue;

			RestoreFileIDs(*device.Inner(), ids);
			for (size_t b = 0; b < device.Binds.size(); ++b)
			{
				string &path = device.Binds[b].InnerPath;
				const size_t start = path.find('/') + 1;
				const size_t end = path.find('/', start);
				saved = ids.find(path.substr(start, end - start));
				if (saved != ids.end())
					path.replace(start, end - start, saved->second);
			}
		}
	}

	for (size_t w = 0; w < patch.Wires.size(); ++w)
	{
		WireDescription &wire = patch.Wires[w];
		if (ids.count(wire.FromDevice))
			wire.FromDevice = ids.find(wire.FromDevice)->second;
		if (ids.count(wire.ToDevice))
			wire.ToDevice = ids.find(wire.ToDevice)->second;
	}

	for (size_t m = 0; m < patch.Midi.size(); ++m)
		if (ids.count(patch.Midi[m].Device))
			patch.Midi[m].Device = ids.find(patch.Midi[m].Device)->second;

	for (Spiral::BoundPanel::Targets::iterator b = patch.Panel.Bindings.begin();
		b != patch.Panel.Bindings.end(); ++b)
		if (ids.count(b->second.Device))
			b->second.Device = ids.find(b->second.Device)->second;
}

bool Describe(Spiral::Core::PatchDescription &patch, SynthModular &o, const string &sidecars)
{
	o.FinishLoading();
	o.FreezeAll();

	patch.Clear();
	patch.Values["application"] = "SpiralSynthModular";
	patch.Voices = o.m_PatchVoices;
	if (o.m_BranchDocument)
		patch.Document = o.m_Document;

	// make external files dir
	bool ExternalDirUsed=false;
	string directoryError;

	const bool saved = (sidecars.empty() || Spumoni::Path::MakeDirectories(sidecars, directoryError))
		&& DescribePage(patch, o, sidecars, -1, ExternalDirUsed, NULL);
	patch.Midi = o.m_MidiMap.Devices;

	map<string, string> ids;
	for (map<int, DeviceWin *>::const_iterator i = o.m_DeviceWinMap.begin(); i != o.m_DeviceWinMap.end(); ++i)
	{
		std::ostringstream runtime;
		runtime << i->first;
		if (!i->second->FileID.empty() && i->second->FileID != runtime.str())
			ids[runtime.str()] = i->second->FileID;
	}

	if (saved && !ids.empty())
		RestoreFileIDs(patch, ids);

	// remove it if it wasn't used
	if (!ExternalDirUsed)
	{
		// i guess rmdir won't work if there is something in the dir
		// anyway, but best to be on the safe side. (could do rm -rf) :)
		rmdir(sidecars.c_str());
	}

	o.ThawAll();
	return saved;
}

bool SynthModular::Apply(
		const Spiral::Core::PatchDescription &patch,
		const string &sidecars,
		bool merge
	)
{
	FreezeAll();

	std::map<std::string, int> ids;

	if (merge)
		Fl_Canvas::ClearSelection(m_Canvas);

	m_AppliedIds.clear();

	if (!merge)
		SetPatchVoices(patch.Voices);

	const bool applied = ApplyPage(patch, sidecars, merge, merge ? m_Canvas->Page() : -1, ids);
	if (applied && !merge)
		m_Canvas->CenterPatch();

	if (!merge)
		m_MidiMap.Devices.clear();

	for (size_t d = 0; d < patch.Midi.size(); ++d)
	{
		std::map<std::string, int>::const_iterator placed = m_AppliedIds.find(patch.Midi[d].Device);

		if (placed == m_AppliedIds.end())
			continue;

		char listed[32];

		snprintf(listed, sizeof listed, "%d", placed->second);
		m_MidiMap.Add(listed);

		for (size_t b = 0; b < patch.Midi[d].Bindings.size(); ++b)
			m_MidiMap.Bind(listed, patch.Midi[d].Bindings[b]);
	}

	m_AppliedIds.clear();

	if (m_MidiPage)
		m_MidiPage->Refresh();

	ThawAll();
	m_Sidecars = sidecars.empty() ? m_FilePath + "_files/" : sidecars;
	RebuildVoices();
	return applied;
}

static bool ParseBindPath(const string &path, string &id, bool &input, int &port)
{
	vector<string> parts;
	string::size_type at = 0;

	for (string::size_type slash; (slash = path.find('/', at)) != string::npos; at = slash + 1)
		parts.push_back(path.substr(at, slash - at));

	parts.push_back(path.substr(at));
	if (parts.size() != 4 || (parts[0] != "Device" && parts[0] != "SubPatch")
		|| (parts[2] != "Input" && parts[2] != "Output"))
		return false;

	id = parts[1];
	input = parts[2] == "Input";
	port = atoi(parts[3].c_str());

	return true;
}

bool SynthModular::ApplyPage(
		const Spiral::Core::PatchDescription &patch,
		const string &sidecars,
		bool merge,
		int page,
		std::map<std::string, int> &ids
	)
{
	const bool shown = page == m_Canvas->Page();

	for (size_t n = 0; !merge && n < patch.Objects.size(); ++n)
	{
		const Spiral::Core::ObjectDescription &object = patch.Objects[n];
		for (size_t d = 0; d < (object.IsComment() ? 1 : object.Devices.size()); ++d)
		{
			const string id = object.IsComment() ? object.Value("patch_id") : object.Devices[d].Value("patch_id");
			char *end = NULL;
			const long number = strtol(id.c_str(), &end, 10);

			if (!id.empty() && !*end && number >= m_NextID && number < INT_MAX)
				m_NextID = static_cast<int>(number) + 1;
		}
	}

	for (size_t n = 0; n < patch.Objects.size(); n++)
	{
		const Spiral::Core::ObjectDescription &object = patch.Objects[n];
		const int x = m_Canvas->PatchOriginX() + atoi(object.Value("x").c_str());
		const int y = m_Canvas->PatchOriginY() + atoi(object.Value("y").c_str());

		if (object.IsComment())
		{
			DeviceWin *temp = NewComment(COMMENT_ID, x, y);

			if (!temp)
				continue;

			const int ID = m_NextID++;
			temp->m_DeviceGUI->SetID(ID);
			m_DeviceWinMap[ID] = temp;
			m_Canvas->SetPageOf(ID, page);
			Fl_CommentGUI *comment = static_cast<Fl_CommentGUI *>(temp->m_DeviceGUI);
			comment->SetComment(object.Value("text"));
			if (!merge && !object.Value("patch_id").empty())
				comment->SetPatchID(object.Value("patch_id"));

			if (!shown)
				temp->m_DeviceGUI->hide();
			else if (merge)
				Fl_Canvas::AppendSelection(ID, m_Canvas);

			continue;
		}

		for (size_t d = 0; d < object.Devices.size(); d++)
		{
			const Spiral::Core::DeviceDescription &input = object.Devices[d];
			const string PatchID = input.Value("patch_id");
			const int PluginID = atoi(input.Value("id").c_str());

			Spiral::Core::DeviceDescription monitor;
			const bool oldVoice = (PluginID == 1 || PluginID == 123) && input.Value("key").empty()
				&& input.FindProperty("MONITOR VOICE") && !input.FindProperty("SELECTED MONITOR VOICE");
			if (oldVoice)
			{
				monitor = input;
				monitor.FindProperty("MONITOR VOICE")->Name = "SELECTED MONITOR VOICE";
			}

			const Spiral::Core::DeviceDescription &device = oldVoice ? monitor : input;

			if (merge && page != -1 && RootOnlyDevice(device))
				continue;

			if (ids.find(PatchID) != ids.end())
			{
				SpiralInfo::Alert("Duplicate device ID found in file - aborting load");

				return false;
			}

			char *end = NULL;
			int ID = (int)strtol(PatchID.c_str(), &end, 10);
			if (merge || PatchID.empty() || *end || ID < 0 || m_DeviceWinMap.find(ID) != m_DeviceWinMap.end())
				ID = m_NextID++;

			ids[PatchID] = ID;
			m_AppliedIds[PatchID] = ID;

			if (!merge && m_NextID <= ID)
				m_NextID = ID + 1;

			if (device.IsSubPatch())
			{
				SubPatchDevice *box = new SubPatchDevice;
				box->Document = device.Inner()->Document;
				box->DocumentVoices = device.Inner()->Voices;

				for (size_t k = 0; k < device.Inputs.size(); ++k)
					box->Inputs.push_back(BoundaryPort(-1, -1, device.Inputs[k].Name, device.Inputs[k].Type));

				for (size_t k = 0; k < device.Outputs.size(); ++k)
					box->Outputs.push_back(BoundaryPort(-1, -1, device.Outputs[k].Name,
						device.Outputs[k].Type));

				for (size_t b = 0; b < device.Binds.size(); ++b)
				{
					vector<BoundaryPort> &ports = device.Binds[b].OuterIsInput ? box->Inputs : box->Outputs;
					if (ports.size() <= device.Binds[b].OuterIndex)
						ports.resize(device.Binds[b].OuterIndex + 1);
				}

				const string title = object.Value("text").empty() ? string("SubPatch") : object.Value("text");
				DeviceWin *temp = NewSubPatch(x, y, title, box, device.Config);
				if (!merge)
					temp->FileID = PatchID;
				temp->m_DeviceGUI->SetID(ID);

				m_DeviceWinMap[ID] = temp;
				m_Canvas->SetPageOf(ID, page);
				m_Canvas->SetBox(ID, box);
				std::map<std::string, int> inner;

				if (device.Inner() && !ApplyPage(*device.Inner(), sidecars, merge, ID, inner))
					return false;

				box->Panel = device.Inner()->Panel;
				for (Spiral::BoundPanel::Targets::iterator it = box->Panel.Bindings.begin();
					it != box->Panel.Bindings.end();)
				{
					Spiral::BoundPanel::Targets::iterator binding = it++;
					std::map<std::string, int>::const_iterator found = inner.find(binding->second.Device);
					if (found == inner.end())
						box->Panel.Remove(binding->first);
					else
					{
						std::ostringstream id;
						id << found->second;
						binding->second.Device = id.str();
					}
				}

				box->PanelChanged();

				for (size_t b = 0; b < device.Binds.size(); ++b)
				{
					string innerId;
					bool input;
					int port;
					std::map<std::string, int>::const_iterator found;

					if (!ParseBindPath(device.Binds[b].InnerPath, innerId, input, port)
					    || (found = inner.find(innerId)) == inner.end() || input != device.Binds[b].OuterIsInput)
					{
						cerr << "SSM: SubPatch bind " << device.Binds[b].InnerPath << " leads nowhere.\n";

						continue;
					}

					BoundaryPort &bound = (input ? box->Inputs : box->Outputs)[device.Binds[b].OuterIndex];
					bound.InnerID = found->second;
					const Spiral::Core::DeviceDescription *child = device.Inner()->FindDevice(innerId);
					const std::vector<Spiral::Core::PortName> &ports = input ? child->Inputs : child->Outputs;
					bound.InnerPort = m_Canvas->SavedPort(found->second, input, port,
						port >= 0 && size_t(port) < ports.size() ? ports[port].Name : string());
				}

				m_Canvas->SetBox(ID, box);

				if (temp->m_DeviceGUI->GetPluginWindow() && object.Value("collapsed") == "false")
				{
					if (Spiral::Panels::PanelWindow *panel =
							dynamic_cast<Spiral::Panels::PanelWindow *>(temp->m_DeviceGUI->GetPluginWindow()))
						panel->Update();
					temp->m_DeviceGUI->Maximise();
					temp->m_DeviceGUI->position(x, y);
				}

				if (!shown)
					temp->m_DeviceGUI->hide();
				else if (merge)
					Fl_Canvas::AppendSelection(ID, m_Canvas);

				continue;
			}

			DeviceWin *temp = NewDeviceWin(PluginID, x, y,
				(PluginID == Spiral::Core::EventMapImport::Sequencer && device.Value("version") != "5")
				|| !device.Value("key").empty()
				|| PluginID == SubPatchDevice::Class().ID);

			if (!temp)
			{
				SpiralInfo::Alert("Error in patch, can't really recover data from here on.");

				return false;
			}

			const bool named = object.Values.count("text") != 0;
			const string title = named ? object.Value("text") : device.Value("name");
			if (!merge)
				temp->FileID = PatchID;
			temp->m_DeviceGUI->SetID(ID);
			if (named || !title.empty())
				temp->m_DeviceGUI->SetName(title);

			temp->m_Device->SetUpdateInfoCallback(ID, cb_UpdatePluginInfo);
			m_DeviceWinMap[ID] = temp;
			m_Canvas->SetPageOf(ID, page);

			if (UnavailablePlugin *missingDevice = dynamic_cast<UnavailablePlugin*>(temp->m_Device))
			{
				missingDevice->SetDefinition(device, title, object);
				const string label = title.empty() ? string("Plugin") : title;
				temp->m_DeviceGUI->SetName(label + " (unavailable)");
				cerr << "SSM: Missing plugin " << label << " (" << PluginID
					<< "); preserving its state and wires.\n";
			}

			Spiral::Core::Description state;
			Spiral::File::PatchFile::Describe(device, state);
			temp->m_Device->Migrate(state);
			Spiral::Core::Description::Reader values(state);
			temp->m_Device->Apply(values);
#ifdef HAVE_LADSPA
			if (PluginID == LADSPAPlugin::Class().ID)
				temp->m_Device->RestoreUnavailablePorts(device.Inputs.size(), device.Outputs.size());
#endif

			const int savedID = merge && !PatchID.empty() && !*end ? (int)strtol(PatchID.c_str(), NULL, 10) : -1;
			temp->m_Device->LoadExternalFiles(sidecars.empty() ? m_FilePath + "_files/" : sidecars, savedID);

			temp->m_Device->GetChannelHandler()->FlushChannels();
			if ((!device.Inputs.empty() || !device.Outputs.empty()) &&
			    !dynamic_cast<UnavailablePlugin *>(temp->m_Device))
			{
				Spumoni::Owner<DeviceWin::ImportedState>::Ptr imported(new DeviceWin::ImportedState);
				DescribeDeviceState(*temp, imported->Local);
				NormalizeNamedRevision(PluginID, imported->Local);
				const Spiral::Core::DeviceDescription &local = imported->Local;

				if ((device.HasValue("effect.ID") && !local.HasValue("effect.Label")) ||
				    device.Properties != local.Properties || device.Inputs != local.Inputs ||
				    device.Outputs != local.Outputs || device.Value("version") != local.Value("version"))
				{
					imported->File = device;
					UpgradePortLabels(PluginID, imported->File.Inputs, local.Inputs);
					UpgradePortLabels(PluginID, imported->File.Outputs, local.Outputs);

					if (PluginID == 6 || PluginID == 55 || PluginID == 86 || PluginID == 125 || PluginID == 126)
					{
						for (size_t p = 0; p < local.Properties.size(); ++p)
						{
							const Spiral::Core::PropertyDescription &field = local.Properties[p];
							Spiral::Core::PropertyDescription *saved = imported->File.FindProperty(field.Name);

							if (saved && saved->PropertyClassName == "UnsignedProperty" &&
							    field.PropertyClassName == "SignedProperty" && saved->Value() == field.Value())
								saved->PropertyClassName = field.PropertyClassName;
						}
					}

					if (PluginID == 0 || PluginID == 2)
					{
						for (size_t p = 0; p < local.Properties.size(); ++p)
						{
							const Spiral::Core::PropertyDescription &field = local.Properties[p];
							const bool keep = PluginID == 2 ? field.Name == "VOICE LANES" :
								field.Name == "MODE" || field.Name == "BACKEND" || field.Name == "DESTINATION";
							if (keep && state.Find(field.Name) < 0)
								imported->File.Properties.push_back(field);
						}
					}

					const bool midiSettings = PluginID == 2 && state.Version() <= 4;
					if (midiSettings || (PluginID == 21 && state.Version() == 2) ||
					    (PluginID == DiskWriterPlugin::Class().ID && state.Version() <= 3))
						imported->File.SetValue("version", local.Value("version"));
					const bool namedCounter = PluginID == 45 && state.Named() && state.Version() <= 1;

					if (namedCounter || midiSettings || PluginID == DiskWriterPlugin::Class().ID
						|| (PluginID == 281 && state.Version() == 1)
						||
					    (PluginID == 21 && state.Version() <= 2 && (state.Named() || device.Properties.empty())))
					{
						for (size_t p = 0; p < local.Properties.size(); ++p)
						{
							const Spiral::Core::PropertyDescription &field = local.Properties[p];
							if (PluginID == 281 && field.Type != "numeric")
								continue;

							Spiral::Core::PropertyDescription *saved = imported->File.FindProperty(field.Name);
							if (saved)
								*saved = field;
							else
								imported->File.Properties.push_back(field);
						}
					}

					if ((device.Value("version") == "1" && state.Version() == 2 &&
					     (PluginID == 4 || PluginID == 23 || PluginID == 49 || PluginID == 121 || PluginID == 124)) ||
					    (PluginID == 52 && device.Value("version") == "2" && state.Version() == 3))
						RetainMigratedFields(imported->File, state, local);
#ifdef HAVE_LADSPA
					if (PluginID == LADSPAPlugin::Class().ID && state.Named() &&
					    (state.Version() == 9 || state.Version() == 10))
					{
						imported->File.SetValue("version", local.Value("version"));
						imported->File.Properties = local.Properties;

						for (size_t p = 0; p < device.Properties.size(); ++p)
						{
							const Spiral::Core::PropertyDescription &field = device.Properties[p];
							if (!LADSPAPlugin::IsSavedSetting(field.Name))
								imported->File.Properties.push_back(field);
						}
					}
#endif

					if (PluginID == Spiral::Core::EventMapImport::Sequencer && state.Find("SEQUENCER PORTS") >= 0)
					{
						imported->File.SetValue("version", local.Value("version"));
						imported->File.Properties = local.Properties;
						imported->File.Inputs = local.Inputs;
						imported->File.Outputs = local.Outputs;
					}

					if (PluginID == 52 && state.Version() == 3 && device.Inputs.size() != local.Inputs.size())
					{
						const size_t common = std::min(device.Inputs.size(), local.Inputs.size());
						if (std::equal(device.Inputs.begin(), device.Inputs.begin() + common, local.Inputs.begin()))
							imported->File.Inputs = local.Inputs;
					}

					NormalizeNamedRevision(PluginID, imported->File);
					if (imported->File.Value("version") == local.Value("version") &&
					    (state.Named() || device.Properties.empty()) &&
					    !device.HasValue("effect.ID") &&
#ifdef HAVE_LADSPA
					    PluginID != LADSPAPlugin::Class().ID &&
#endif
					    imported->File.Inputs.size() == local.Inputs.size() &&
					    imported->File.Outputs.size() == local.Outputs.size())
					{
						for (size_t p = 0; p < local.Properties.size(); ++p)
						{
							const Spiral::Core::PropertyDescription &field = local.Properties[p];
							if (!imported->File.FindProperty(field.Name))
								imported->File.Properties.push_back(field);
						}
					}

					temp->Imported.reset(imported.release());
				}
			}


			if (temp->m_DeviceGUI->GetPluginWindow())
			{
				if (SpiralPluginGUI *gui = dynamic_cast<SpiralPluginGUI *>(temp->m_DeviceGUI->GetPluginWindow()))
					gui->UpdateValues(temp->m_Device);

				Spiral::Panels::PanelWindow *window =
					dynamic_cast<Spiral::Panels::PanelWindow *>(temp->m_DeviceGUI->GetPluginWindow());
				if (window)
					window->LoadState(object.State);

				if (object.Value("collapsed") == "true")
				{
					temp->m_DeviceGUI->Minimise();
				}
				else
				{
					temp->m_DeviceGUI->Maximise();
					temp->m_DeviceGUI->position(x, y);
				}
			}

			if (!shown)
				temp->m_DeviceGUI->hide();
			else if (merge)
				Fl_Canvas::AppendSelection(ID, m_Canvas);
		}
	}

	for (size_t w = 0; w < patch.Wires.size(); ++w)
	{
		std::map<std::string, int>::const_iterator from = ids.find(patch.Wires[w].FromDevice);
		std::map<std::string, int>::const_iterator to = ids.find(patch.Wires[w].ToDevice);

		if (from != ids.end())
			NoteUnavailablePort(m_DeviceWinMap, from->second, false, atoi(patch.Wires[w].FromPort.c_str()));

		if (to != ids.end())
			NoteUnavailablePort(m_DeviceWinMap, to->second, true, atoi(patch.Wires[w].ToPort.c_str()));
	}

	::Apply(patch, *m_Canvas, ids);

	return true;
}

//////////////////////////////////////////////////////////////////////////////////////////

// Callbacks

/////////////////////////////////
// File Menu & associated buttons

// New

inline void SynthModular::cb_New_i (Fl_Widget *o, void *v)
{
	if (m_DeviceWinMap.size()>0 && !Pawfal_YesNo ("New - Lose changes to current patch?"))
		return;

	m_TopWindow->label (TITLEBAR.c_str());
	ClearUp();
	m_SavePointCount = 0;
	m_FilePath.clear();
	m_BranchID.clear();
	m_Document = Spiral::File::DocumentSection();
	m_ProjectMetadata.clear();
	m_ImportedSource.clear();
	m_BranchDocument = false;

	if (m_Drawer)
		m_Drawer->Bind(&m_Document);
}

void SynthModular::cb_New (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_New_i (o, v);
}

// Load

void SynthModular::ChooseAndLoadPatch(const char *directory)
{
	if (m_DeviceWinMap.size()>0 && !Pawfal_YesNo ("Load - Lose changes to current patch?"))
		return;

	char *fn=fl_file_chooser (directory ? "Load an example patch" : "Load a patch",
		"SSM Patches (*.{ssm,ssmp})\tSSM Project (*.ssmp)\tLegacy SSM (*.ssm)", directory);

	if (fn && *fn!='\0')
		LoadPatch(fn);
}

inline void SynthModular::cb_Load_i (Fl_Widget *o, void *v)
{
	ChooseAndLoadPatch(NULL);
}

void SynthModular::cb_Examples(Fl_Widget *o, void *v)
{
	Spiral::Core::ApplicationPaths *paths = Spiral::Core::ApplicationPaths::Get();
	std::string directory = paths->For(Spiral::Core::ApplicationPaths::Examples).GetFullPath("");

	if (directory.empty())
	{
		fl_message("Examples were not found under the install prefix or the application bundle.");

		return;
	}

	if (directory[directory.size() - 1] != '/')
		directory += "/";

	((SynthModular*)v)->ChooseAndLoadPatch(directory.c_str());
}

void SynthModular::cb_Load(Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_Load_i (o, v);
}

// Save

inline void SynthModular::cb_Save_i (Fl_Widget *o, void *v)
{
	if (m_FilePath.empty())
	{
		cb_SaveAs_i(o, v);

		return;
	}

	if (Spiral::File::Project::PathLooksLikePackage(m_FilePath))
		SaveBranch();
	else
		cb_SaveAs_i(o, v);
}

void SynthModular::cb_Save (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_Save_i (o, v);
}

inline void SynthModular::cb_SaveAs_i (Fl_Widget *o, void *v)
{
	char *fn=fl_file_chooser("Save a patch", "SSM Project (*.ssmp)", NULL);
	if (fn && *fn!='\0')
	{
		if (Spumoni::Path::IsFile(fn))
		{
			if (!Pawfal_YesNo ("File [%s] exists, overwrite?", fn))
				return;
		}
          // Same package: overwrite the open branch and keep the others.
          if (Spiral::File::Project::PathLooksLikePackage(fn)
		    && Spumoni::Project::SameFile(m_FilePath, fn))
		{
			SaveBranch(false);

			return;
		}

		SavePatch(fn);
	}
}

void SynthModular::cb_SaveAs (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_SaveAs_i (o, v);
}

// Merge

inline void SynthModular::cb_Merge_i (Fl_Widget *o, void *v)
{
       char *fn = fl_file_chooser ("Merge a patch",
	                            "SSM Patches (*.{ssm,ssmp})\tSSM Project (*.ssmp)\tLegacy SSM (*.ssm)", NULL);

	if (fn && *fn!='\0')
		MergePatch(fn);
}

void SynthModular::cb_MergeAsSubPatch (Fl_Widget *o, void *v)
{
	SynthModular *synth = (SynthModular *)v;
	const char *fn = fl_file_chooser ("Merge a patch as a subpatch",
	                                  "SSM Patches (*.{ssm,ssmp})\tSSM Project (*.ssmp)\tLegacy SSM (*.ssm)", NULL);

	if (!fn || !*fn)
		return;

	const string path = fn;
	const size_t slash = path.find_last_of("/\\");
	string name = slash == string::npos ? path : path.substr(slash + 1);
	const size_t dot = name.find_last_of('.');

	if (dot != string::npos && dot > 0)
		name = name.substr(0, dot);

	const char *title = fl_input("Group name:", name.c_str());
	if (!title)
		return;

	const string group = title;
	synth->MergeInstrument(path.c_str(), group);
}

void SynthModular::OpenDropped(const string &path)
{
	const size_t dot = path.find_last_of('.');
	string extension = dot == string::npos ? string() : path.substr(dot);

	for (size_t i = 0; i < extension.size(); ++i)
		extension[i] = tolower((unsigned char)extension[i]);
	if (!Spiral::File::Project::PathLooksLikePackage(path) && extension != ".ssm")
	{
		fl_message("%s is not an SSM patch.\nPatches are .ssmp projects or legacy .ssm files.", path.c_str());
		return;
	}

	if (m_DeviceWinMap.empty())
	{
		LoadPatch(path.c_str());
		return;
	}

	const size_t slash = path.find_last_of("/\\");
	const string name = slash == string::npos ? path : path.substr(slash + 1);

	switch (fl_choice("Merge %s into this patch, or open it in place of this patch?\n"
	                  "Opening it loses changes to this patch that are not saved.",
	                  "Cancel", "Merge", "Open", name.c_str()))
	{
		case 1:
			MergePatch(path.c_str());
			break;
		case 2:
			LoadPatch(path.c_str());
			break;
	}
}

void SynthModular::cb_DropFile(Fl_Canvas *o, void *v)
{
	((SynthModular *)v)->OpenDropped(o->DroppedFile());
}

static unsigned OmitHostIO(Spiral::Core::PatchDescription &patch)
{
	std::set<string> gone;

	for (size_t n = patch.Objects.size(); n-- > 0; )
	{
		vector<Spiral::Core::DeviceDescription> &devices = patch.Objects[n].Devices;

		for (size_t d = devices.size(); d-- > 0; )
			if (RootOnlyDevice(devices[d]))
			{
				gone.insert(devices[d].Value("patch_id"));
				devices.erase(devices.begin() + d);
				if (devices.empty())
					patch.Objects.erase(patch.Objects.begin() + n);
			}
	}

	for (size_t w = patch.Wires.size(); w-- > 0; )
		if (gone.count(patch.Wires[w].FromDevice) || gone.count(patch.Wires[w].ToDevice))
			patch.Wires.erase(patch.Wires.begin() + w);

	return (unsigned)gone.size();
}

void SynthModular::MergeInstrument(const char *fn, const string &title)
{
	Spiral::File::DocumentSection document;
	const int before = m_NextID;
	MergePatch(fn, true, &document);
	if (m_NextID != before)
		GroupSelection(title, &document);
}

void SynthModular::MergePatch(const char *fn, bool asSubPatch, Spiral::File::DocumentSection *instrument)
{
	std::stringstream packaged;
	std::string source;
	SSMCompat::shared_ptr<Spiral::File::Project> project;
	std::string sidecars;

	if (Spiral::File::Project::PathLooksLikePackage(fn))
	{
		project.reset(new Spiral::File::Project(fn));
		std::string error;

		if (!project->OpenPackage("", error))
		{
			fl_message("%s", error.c_str());

			return;
		}

		if (project->Source().Empty() && !project->HasPatch())
		{
			fl_message("This SSM Project has no patch in it.");

			return;
		}

		source = project->Source().Bytes();
		sidecars = project->SidecarDirectory();
	}
	else
	{
		std::string error;
		if (!Spumoni::Path::ReadFile(fn, source, error))
			return;
	}

	packaged.str(source);
	m_MergeFilePath = fn;
	std::string json = project.get() && project->HasPatch() ? project->Patch().Bytes() : JSONDocument(packaged);
	if (!json.empty())
	{
		Spiral::Core::PatchDescription patch;
		std::string error;

		if (!Spiral::File::PatchFile::ReadText(json, patch, error))
		{
			fl_message("%s", error.c_str());

			return;
		}

		if (project.get())
		{
			if (!project->ResolveSamples(patch, error))
			{
				fl_message("%s", error.c_str());
				return;
			}

			Spiral::File::PatchFile::ApplySchema(project->Schema().Bytes(), patch);
		}

		Spiral::File::DocumentSection sourceDocument = patch.Document;
		if (project)
			sourceDocument.Inherit(project->GetDocument());
		if (instrument)
			*instrument = sourceDocument;
		else if (!asSubPatch)
		{
			for (size_t i = 0; i < patch.Objects.size(); ++i)
			{
				Spiral::Core::ObjectDescription &object = patch.Objects[i];
				for (size_t n = 0; n < object.Devices.size(); ++n)
				{
					Spiral::Core::DeviceDescription &device = object.Devices[n];
					if (device.Inner())
						device.Inner()->Document.Inherit(sourceDocument);
				}
			}
		}

		if (asSubPatch)
			OmitHostIO(patch);
		Apply(patch, sidecars, true);
	}
	else
	{
		if (instrument && project)
			*instrument = project->GetDocument();
		Spiral::Core::PositionalReader *reader = ContractReader();
		std::string error;

		if (!reader || !reader->PrepareForLoad(source, error) || !reader->Complete())
		{
			fl_message("%s", error.empty() ? "Cannot merge an incomplete positional patch" : error.c_str());
			return;
		}

		packaged.clear();
		packaged.str(source);
		StreamPatchIn(packaged, true, sidecars, false, reader, asSubPatch);
	}

	if (project)
		m_SampleProjects.push_back(project);
}

void SynthModular::cb_Merge (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->parent()->user_data()))->cb_Merge_i (o, v);
}

// Close

inline void SynthModular::cb_Close_i (Fl_Widget *o, void *v)
{
       // Leave widgets alive until engine and plugin cleanup has finished.
       m_SettingsWindow->hide();
	m_TopWindow->hide();
}

void SynthModular::cb_Close (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_Close_i (o, v);
}

/////////////////////////////////
// Edit Menu

// Cut

inline void SynthModular::cb_Cut_i(Fl_Widget *o, void *v)
{
	if (! m_Canvas->HaveSelection())
		return;

	// show some warning here
	cb_Copy_i (o, v);  // should we be calling an inline function here??????

	for (unsigned int i=0; i<m_Canvas->Selection().m_DeviceIds.size(); i++)
	{
		int ID = m_Canvas->Selection().m_DeviceIds[i];
		std::map<int,DeviceWin*>::iterator found = m_DeviceWinMap.find(ID);

		if (found == m_DeviceWinMap.end() || !found->second || !found->second->m_DeviceGUI)
			continue;

		Fl_DeviceGUI::Kill(found->second->m_DeviceGUI);
	}

	Fl_Canvas::ClearSelection(m_Canvas);
}

void SynthModular::cb_Cut (Fl_Widget *o, void *v)
{
	if (!v)
		return;

	((SynthModular*)v)->cb_Cut_i (o, v);
}

// Copy

inline void SynthModular::cb_Copy_i (Fl_Widget *o, void *v)
{
	if (! m_Canvas->HaveSelection())
		return;

	const CanvasGroup selection = m_Canvas->Selection();
	const std::set<int> only(selection.m_DeviceIds.begin(), selection.m_DeviceIds.end());
	bool external = false;
	FinishLoading();
	FreezeAll();
	m_CopiedPatch.Clear();
	DescribePage(m_CopiedPatch, *this, string(), m_Canvas->Page(), external, &only);
	ThawAll();
	m_CopiedFrom = m_FilePath;
	m_ClipboardProjects = m_SampleProjects;
	Fl_Canvas::EnablePaste (m_Canvas);
}

void SynthModular::cb_Copy (Fl_Widget *o, void *v)
{
	if (!v)
		return;

	((SynthModular*)v)->cb_Copy_i (o, v);
}

// Paste

inline void SynthModular::cb_Paste_i (Fl_Widget *o, void *v)
{
	PasteCopied(false);
}

void SynthModular::cb_Paste (Fl_Widget *o, void *v)
{
	if (!v)
		return;

	((SynthModular*)v)->cb_Paste_i (o, v);
}

void SynthModular::cb_PasteAsSubPatch (Fl_Widget *o, void *v)
{
	if (!v)
		return;

	((SynthModular*)v)->PasteCopied(true);
}

static const int PASTE_OFFSET = 20;

void SynthModular::PasteCopied(bool grouped)
{
	if (m_CopiedPatch.Objects.empty())
		return;

	string title;

	if (grouped)
	{
		const char *name = fl_input("Group name:", "Group");
		if (!name)
			return;

		title = name;
	}

	Spiral::Core::PatchDescription pasted(m_CopiedPatch);

	for (size_t n = 0; n < pasted.Objects.size(); ++n)
	{
		Spiral::Core::ObjectDescription &object = pasted.Objects[n];
		char at[32];

		snprintf(at, sizeof at, "%d", atoi(object.Value("x").c_str()) + PASTE_OFFSET);
		object.SetValue("x", at);
		snprintf(at, sizeof at, "%d", atoi(object.Value("y").c_str()) + PASTE_OFFSET);
		object.SetValue("y", at);
	}

	if ((grouped || m_Canvas->Page() != -1) && OmitHostIO(pasted))
	{
		if (pasted.Objects.empty())
		{
			fl_message("JACK, Output, MIDI, Keyboard, Matrix and Sequencer can't be pasted into a SubPatch.");

			return;
		}

		fl_message("JACK, Output, MIDI, Keyboard, Matrix and Sequencer were not pasted into the SubPatch.");
	}

	if (!Apply(pasted, m_CopiedFrom.empty() ? string() : m_CopiedFrom + "_files/", true))
		return;

	for (size_t n = 0; n < m_ClipboardProjects.size(); ++n)
	{
		const SSMCompat::shared_ptr<Spiral::File::Project> &project = m_ClipboardProjects[n];
		if (std::find(m_SampleProjects.begin(), m_SampleProjects.end(), project) == m_SampleProjects.end())
			m_SampleProjects.push_back(project);
	}

	if (grouped)
		GroupSelection(title);
}

// Delete

inline void SynthModular::cb_Delete_i (Fl_Widget *o, void *v)
{
	m_Canvas->DeleteSelection();
}

void SynthModular::cb_Delete (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_Delete_i (o, v);
}

// Options

inline void SynthModular::cb_Options_i (Fl_Widget *o, void *v)
{
	m_SettingsWindow->show();
}

// View menu

void SynthModular::cb_CenterPatch (Fl_Widget* o, void* v)
{
	((SynthModular*)(o->user_data()))->cb_CenterPatch_i (o, v);
}

inline void SynthModular::cb_CenterPatch_i (Fl_Widget *o, void *v)
{
	m_Canvas->CenterPatch();
}

void SynthModular::cb_Options (Fl_Widget* o, void* v)
{
	((SynthModular*)(o->user_data()))->cb_Options_i (o, v);
}

void SynthModular::cb_Relayout (void* v)
{
	((SynthModular*)v)->LayoutChrome();
}

void SynthModular::cb_AddEvents (void* v)
{
	((SynthModular*)v)->AddEventInput();
}

void SynthModular::cb_DrawerCollapse (void* v)
{
	((SynthModular*)v)->LayoutChrome();
}

// About Patch is the drawer's document section. Asking for it opens the
// drawer when it is a rail; when it is already open there is nothing to do
// but make sure it shows what the patch says now.
inline void SynthModular::cb_AboutPatch_i (Fl_Widget *o, void *v)
{
	if (!m_Drawer)
		return;

	m_Drawer->ShowMidi(false);
	if (m_Drawer->Collapsed())
		m_Drawer->SetCollapsed(false);
	else
		m_Drawer->Refresh();

	LayoutChrome();
}

void SynthModular::cb_AboutPatch (Fl_Widget* o, void* v)
{
	((SynthModular*)v)->cb_AboutPatch_i (o, v);
}

inline void SynthModular::cb_MidiBindings_i (Fl_Widget *o, void *v)
{
	if (!m_Drawer)
		return;

	m_Drawer->ShowMidi(true);
	if (m_Drawer->Collapsed())
		m_Drawer->SetCollapsed(false);
	else
		m_Drawer->Refresh();

	if (m_MidiPage)
		m_MidiPage->Refresh();

	LayoutChrome();
}

void SynthModular::cb_MidiBindings (Fl_Widget* o, void* v)
{
	((SynthModular*)v)->cb_MidiBindings_i (o, v);
}

std::string SynthModular::cb_MidiDeviceName (const std::string &device, void *v)
{
	SynthModular *synth = (SynthModular*)v;
	map<int,DeviceWin*>::iterator i = synth->m_DeviceWinMap.find(atoi(device.c_str()));

	if (i == synth->m_DeviceWinMap.end() || !i->second->m_DeviceGUI)
		return string();

	return i->second->m_DeviceGUI->GetName() + " " + device;
}

void SynthModular::cb_PickMidiDevice (void *v)
{
	SynthModular *synth = (SynthModular*)v;
	if (synth->m_Canvas->Picking() || synth->m_PickDevice >= 0)
		synth->StopMidiPick();
	else
		synth->PickMidiDevice();
}

void SynthModular::cb_PickMidiControl (const std::string &device, void *v)
{
	((SynthModular*)v)->PickMidiControl(atoi(device.c_str()));
}

void SynthModular::cb_LearnMidi (void (*learned)(int, int, void *), void *learnData, void *v)
{
	((SynthModular*)v)->LearnMidi(learned, learnData);
}

void SynthModular::cb_MidiSource (const std::string &source, void *v)
{
	SpiralInfo::MIDIFILE = source;
	((SynthModular*)v)->m_Info.MIDIFILE = source;
	Spiral::Core::MidiDevice::SetDeviceName(source);
}

SpiralPlugin *SynthModular::BoundChild(const SubPatchDevice &box, const string &id, void *data)
{
	SynthModular *host = static_cast<SynthModular *>(data);
	char *end = NULL;
	long value = strtol(id.c_str(), &end, 10);

	if (id.empty() || *end || value < 0 || value > INT_MAX)
		return NULL;

	if (host->m_Canvas->Box(host->m_Canvas->PageOf(int(value))) != &box)
		return NULL;
	return cb_FindDevice(int(value), host);
}

void SynthModular::BeginControlBinding(void *data)
{
	SynthModular *host = static_cast<SynthModular *>(data);
	host->StopMidiPick();
	int page = host->m_Canvas->Page();

	if (!host->m_Canvas->Box(page))
		return;

	host->m_BindPage = page;
	host->m_Canvas->StartPick(cb_DeviceAt, cb_DevicePicked, host,
		"Select a device to expose a property · Esc to cancel");
}

void SynthModular::PickMidiDevice()
{
	StopMidiPick();
	m_Canvas->StartPick(cb_DeviceAt, cb_DevicePicked, this,
		"Click a device to bind its controls to MIDI \xc2\xb7 Esc to stop");

	if (m_MidiPage)
		m_MidiPage->SetPicking(true);
}

void SynthModular::PickMidiControl(int id)
{
	map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(id);

	if (i == m_DeviceWinMap.end() || !i->second->m_DeviceGUI)
		return;

	if (m_PickDevice != id)
	{
		int page = m_BindPage;
		StopMidiPick();
		m_BindPage = page;
		Fl_DeviceGUI *gui = i->second->m_DeviceGUI;
		m_PickOpened = gui->IsMinimised();
		if (m_PickOpened)
			gui->Maximise();

		m_PickDevice = id;
		m_Canvas->Isolate(id);
		m_Canvas->CenterOn(id);
	}

	m_Canvas->StartPick(cb_ControlAt, cb_ControlPicked, this,
		m_BindPage >= 0 ? "Select a bound control · Esc to cancel"
						: "Click a control to bind it to MIDI \xc2\xb7 Esc when done");

	if (m_MidiPage)
		m_MidiPage->SetPicking(true);
}

void SynthModular::StopMidiPick()
{
	if (m_Canvas && m_Canvas->Picking())
		m_Canvas->StopPick();

	if (m_Canvas)
		m_Canvas->Isolate(-1);

	if (m_PickDevice >= 0 && m_PickOpened)
	{
		map<int,DeviceWin*>::iterator i = m_DeviceWinMap.find(m_PickDevice);

		if (i != m_DeviceWinMap.end() && i->second->m_DeviceGUI)
			i->second->m_DeviceGUI->Minimise();
	}

	m_PickDevice = -1;
	m_BindPage = -1;
	m_PickOpened = false;

	if (m_MidiPage)
		m_MidiPage->SetPicking(false);
}

static Spiral::Panels::Panel *PanelOf(DeviceWin *win)
{
	if (!win || !win->m_DeviceGUI || !win->m_Device)
		return NULL;

	Spiral::Panels::PanelWindow *window =
		dynamic_cast<Spiral::Panels::PanelWindow *>(win->m_DeviceGUI->GetPluginWindow());

	return window ? window->GetPanel() : NULL;
}

Fl_Widget *SynthModular::BoundWidget(const Spiral::ControlTarget &target, void *data)
{
	SynthModular &host = *static_cast<SynthModular *>(data);
	const int id = atoi(target.Device.c_str());
	map<int,DeviceWin*>::iterator it = host.m_DeviceWinMap.find(id);
	if (it == host.m_DeviceWinMap.end() || host.m_Canvas->PageOf(id) != host.m_Canvas->Page())
		return NULL;

	Spiral::Panels::Panel *panel = PanelOf(it->second);
	for (size_t i = 0; panel && i < panel->ControlCount(); ++i)
	{
		Spiral::Panels::PanelControl *c = panel->Control(i);
		if (c->Bound() && c->Property() && c->Property()->Name() == target.Property &&
		    (target.Control.empty() || c->Name() == target.Control))
			return Spiral::Panels::FltkView::WidgetOf(*c);
	}
	return NULL;
}

void SynthModular::PreviewBoundControl(const Spiral::ControlTarget &target, void *data)
{
	Fl_Widget *widget = BoundWidget(target, data);
	if (!widget)
		return;

	SynthModular &host = *static_cast<SynthModular *>(data);
	const int id = atoi(target.Device.c_str());
	Fl_DeviceGUI *device = host.m_DeviceWinMap.find(id)->second->m_DeviceGUI;

	if (device->IsMinimised())
		device->Maximise();
	for (Fl_Widget *page = widget; page->parent(); page = page->parent())
		if (Fl_Tabs *tabs = dynamic_cast<Fl_Tabs *>(page->parent()))
			tabs->value(page);
	host.m_Canvas->CenterOn(id);
	host.m_Canvas->Flash(widget);
}

bool SynthModular::cb_DeviceAt (Fl_Canvas *canvas, int x, int y, Fl_Canvas::Pick &out, void *v)
{
	SynthModular *synth = (SynthModular*)v;

	for (int n = canvas->children(); n-- > 0; )
	{
		Fl_DeviceGUI *gui = dynamic_cast<Fl_DeviceGUI*>(canvas->child(n));
		if (!gui || !gui->visible() || x < gui->x() || y < gui->y() || x >= gui->x() + gui->w()
			|| y >= gui->y() + gui->h())
			continue;

		map<int,DeviceWin*>::iterator i = synth->m_DeviceWinMap.find(gui->GetID());

		if (i == synth->m_DeviceWinMap.end() || !PanelOf(i->second))
			return false;

		out.Device = gui->GetID();
		out.X = gui->x();
		out.Y = gui->y();
		out.W = gui->w();
		out.H = gui->h();

		return true;
	}

	return false;
}

void SynthModular::cb_DevicePicked (Fl_Canvas *canvas, const Fl_Canvas::Pick &pick, void *v)
{
	SynthModular *synth = (SynthModular*)v;

	if (pick.Device < 0)
	{
		synth->StopMidiPick();

		return;
	}

	char listed[32];

	snprintf(listed, sizeof listed, "%d", pick.Device);
	if (synth->m_BindPage >= 0)
	{
		if (canvas->PageOf(pick.Device) == synth->m_BindPage)
			synth->PickMidiControl(pick.Device);
		return;
	}

	synth->m_MidiMap.Add(listed);
	if (synth->m_MidiPage)
		synth->m_MidiPage->Refresh();

	synth->PickMidiControl(pick.Device);
}

bool SynthModular::cb_ControlAt (Fl_Canvas *canvas, int x, int y, Fl_Canvas::Pick &out, void *v)
{
	SynthModular *synth = (SynthModular*)v;
	map<int,DeviceWin*>::iterator i = synth->m_DeviceWinMap.find(synth->m_PickDevice);
	Spiral::Panels::Panel *panel = i == synth->m_DeviceWinMap.end() ? NULL : PanelOf(i->second);
	if (!panel)
		return false;

	Spiral::Panels::DeviceSource *source = dynamic_cast<Spiral::Panels::DeviceSource *>(panel->Source());
	int area = -1;

	for (size_t n = 0; n < panel->ControlCount(); ++n)
	{
		Spiral::Panels::PanelControl *control = panel->Control(n);
		Fl_Widget *w = Spiral::Panels::FltkView::WidgetOf(*control);
		if (!w || !w->visible_r() || control->Name().empty() || (synth->m_BindPage < 0 && !control->Drivable()))
			continue;

		if (x < w->x() || y < w->y() || x >= w->x() + w->w() || y >= w->y() + w->h())
			continue;

		if (synth->m_BindPage >= 0 && (!control->Property() || control->Property()->IsReadOnly()
		    || control->Property()->IsCommand() || !control->RowSourceName().empty() || !control->Bound()
		    || !source || !source->BindingWidget(control->Property()->Name())))
			continue;

		if (area >= 0 && w->w() * w->h() >= area)
			continue;

		area = w->w() * w->h();
		out.Device = synth->m_PickDevice;
		out.Control = control->Name();
		out.X = w->x();
		out.Y = w->y();
		out.W = w->w();
		out.H = w->h();
	}

	return area >= 0;
}

void SynthModular::cb_ControlPicked (Fl_Canvas *canvas, const Fl_Canvas::Pick &pick, void *v)
{
	SynthModular *synth = (SynthModular*)v;

	if (pick.Device < 0)
	{
		synth->StopMidiPick();

		return;
	}

	char listed[32];

	snprintf(listed, sizeof listed, "%d", pick.Device);

	if (synth->m_BindPage >= 0)
	{
		const int page = synth->m_BindPage;
		SubPatchDevice *box = canvas->Box(page);
		std::map<int, DeviceWin *>::iterator win = synth->m_DeviceWinMap.find(pick.Device);
		Spiral::Panels::Panel *panel = win == synth->m_DeviceWinMap.end() ? NULL : PanelOf(win->second);
		Spiral::Panels::PanelControl *control = panel ? panel->FindControl(pick.Control) : NULL;
		const Spiral::Panels::PanelProperty *field = control ? control->Property() : NULL;

		if (!box || canvas->PageOf(pick.Device) != page || !field || field->IsReadOnly())
		{
			synth->StopMidiPick();
			return;
		}

		const string property = field->Name(), pickedName = pick.Control;
		string label = field->Label;
		Spiral::BoundRadio radio;
		Spiral::Panels::CheckBoxControl *check = dynamic_cast<Spiral::Panels::CheckBoxControl *>(control);
		bool isRadio = check && check->RadioChoice(radio.Choice, radio.Glyph, radio.Text, label);
		std::vector<double> choices;
		Spiral::Panels::DeviceSource *source = dynamic_cast<Spiral::Panels::DeviceSource *>(panel->Source());
		const char *widget = source ? source->BindingWidget(property, &choices) : NULL;
		synth->StopMidiPick();

		if (widget)
			synth->m_Drawer->OfferBinding(page, listed, property, widget, label, choices, pickedName,
				isRadio ? &radio : NULL);
		return;
	}

	if (synth->m_MidiPage)
		synth->m_MidiPage->EditBinding(listed, pick.Control);

	synth->PickMidiControl(pick.Device);
}

/////////////////////////////////
// Help Menu

// Laid out like the gtk hosts' about dialog: the icon beside a block of
// text, the version from the build, the lines from the Options panel,
// Dave's copyright, the site and the licence. Modal, and gone on OK or
// Escape; nothing in it is live, so it is built each time it is asked for
// rather than kept around.
static void ShowAbout(const string &title, Fl_Image *icon, const vector<string> &lines, Fl_Callback *close)
{
	const int Pad = 16;
	const int IconSize = 64;
	const int TextX = Pad + IconSize + Pad;
	const int Width = 440;
	const int LineHeight = 16;
	const int ButtonHeight = 26;
	const int TextWidth = Width - TextX - Pad;
	vector<int> heights;
	int TextHeight = 0;

	for (size_t i = 0; i < lines.size(); ++i)
	{
		int width = TextWidth, height = 0;
		fl_font (i == 0 ? FL_HELVETICA_BOLD : FL_HELVETICA, i == 0 ? 14 : 11);
		fl_measure (lines[i].c_str(), width, height, 0);
		heights.push_back (height > LineHeight ? height + 2 : LineHeight);
		TextHeight += heights[i];
	}

	const int Height = Pad + (TextHeight > IconSize ? TextHeight : IconSize) + Pad + ButtonHeight + Pad;

     // The (w, h, label) form ends whatever group is current, so this is a
     // window of its own and not a subwindow of the last group begun.
     Fl_Double_Window About (Width, Height);
	About.copy_label (("About " + title).c_str());
	About.position ((Fl::w()/2) - (Width/2), (Fl::h()/2) - (Height/2));
	About.color (SpiralInfo::GUICOL_Tool);

	Fl_Box *iconbox = new Fl_Box (Pad, Pad, IconSize, IconSize, "");
	iconbox->box (FL_NO_BOX);
	iconbox->image (icon);

	int y = Pad;

	for (size_t i = 0; i < lines.size(); y += heights[i], ++i)
	{
		string text;

		for (size_t c = 0; c < lines[i].size(); ++c)
			text += lines[i][c] == '@' ? string ("@@") : string (1, lines[i][c]);

		Fl_Box *line = new Fl_Box (TextX, y, TextWidth, heights[i]);
		line->copy_label (text.c_str());
		line->box (FL_NO_BOX);
		line->labelsize (i == 0 ? 14 : 11);

		if (i == 0)
			line->labelfont (FL_BOLD);

		line->align (FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	}

	Fl_Return_Button ok (Width - Pad - 80, Height - Pad - ButtonHeight, 80, ButtonHeight, "OK");
	ok.box (FL_PLASTIC_UP_BOX);
	ok.labelsize (11);
	ok.callback (close, &About);

	About.end();
	About.set_modal();
	About.show();

	while (About.shown())
		Fl::wait();
}

inline void SynthModular::cb_About_i (Fl_Widget *o, void *v)
{
	vector<string> lines;
	lines.push_back ("SpiralSynthModular");
	lines.push_back ("Version " + VER_STRING);
	lines.push_back ("");
	lines.push_back ("We are the music makers");
	lines.push_back ("We are the dreamers of dreams");
	lines.push_back ("");
	lines.push_back ("Copyright \xc2\xa9 Dave Griffiths 2002-2006 and contributors");
	lines.push_back ("http://www.pawfal.org");
	lines.push_back ("GNU General Public License, version 2 or later");

	Fl_Pixmap icon (SpiralIcon_xpm);
	ShowAbout (lines[0], &icon, lines, cb_CloseAbout);
}

void SynthModular::AboutDevice(int id)
{
	map<int,DeviceWin*>::iterator found = m_DeviceWinMap.find(id);

	if (found == m_DeviceWinMap.end())
		return;

	DeviceWin *device = found->second;
	const Spiral::Core::DeviceClass *kind = Spiral::Core::DeviceClassRegistry::Get()->Find(device->m_PluginID);
	SpiralPluginGUI *panel = dynamic_cast<SpiralPluginGUI *>(device->m_DeviceGUI->GetPluginWindow());
	HostedPlugin *hosted = dynamic_cast<HostedPlugin *>(device->m_Device);
	const string given = device->m_DeviceGUI->ShownName();
	string name = panel ? panel->GetTitle() : string();

	if (name.empty())
		name = kind ? kind->Name : given;

	vector<string> lines(1, name);

	if (!hosted || !hosted->DescribeHosted(lines))
	{
		if (kind && !kind->Version.empty())
			lines.push_back("Version: " + kind->Version);

		string authors;

		for (size_t a = 0; kind && a < kind->Authors.size(); ++a)
			authors += (a ? ", " : "") + kind->Authors[a];

		if (!authors.empty())
			lines.push_back("Authors: " + authors);

		if (kind && !kind->Category.empty())
			lines.push_back("Category: " + kind->Category);

		stringstream number;
		number << device->m_PluginID;
		lines.push_back("Plugin ID: " + number.str());
	}

	if (given != name)
		lines.push_back("Instance: " + given);

	Fl_Image *icon = panel ? Fl_DeviceGUI::CollapsedIcon(panel->GetIcon()) : NULL;

	if (!icon && kind)
		icon = Fl_DeviceGUI::CollapsedIcon(*kind);

	ShowAbout(name, icon, lines, cb_CloseAbout);
}

void SynthModular::cb_AboutDevice(Fl_Widget *o, void *v)
{
	((SynthModular*)v)->AboutDevice(((Fl_DeviceGUI*)o)->GetID());
}

void SynthModular::cb_About (Fl_Widget* o, void* v)
{
	((SynthModular*)v)->cb_About_i (o, v);
}

void SynthModular::cb_CloseAbout (Fl_Widget* o, void* v)
{
	((Fl_Window*)v)->hide();
}

/////////////////////////////////
// Plugin Menu

// This callback has the name that the callback for the canvas menu
// used to have please note - that is now NewDeviceFromCanvasMenu

inline void SynthModular::cb_NewDeviceFromMenu_i (Fl_Widget *o, void *v)
{
	AddDevice (*((int*)v));
}

void SynthModular::cb_NewDeviceFromMenu (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_NewDeviceFromMenu_i (o, v);
}

// (Plugin Buttons)

inline void SynthModular::cb_NewDevice_i (Fl_Button *o, void *v)
{
	AddDevice (*((int*)v));
}

void SynthModular::cb_NewDevice (Fl_Button *o, void *v)
{
	((SynthModular*)(o->parent()->user_data()))->cb_NewDevice_i (o, v);
}

// (Plugin Canvas Menu)

inline void SynthModular::cb_NewDeviceFromCanvasMenu_i (Fl_Canvas* o, void* v)
{
	AddDevice(*((int*)v),*((int*)v+1),*((int*)v+2));
}

void SynthModular::cb_NewDeviceFromCanvasMenu(Fl_Canvas* o, void* v)
{
	((SynthModular*)(o->user_data()))->cb_NewDeviceFromCanvasMenu_i(o,v);
}


/////////////////////////////////
// Audio Menu

// Play / Pause

inline void SynthModular::cb_PlayPause_i (Fl_Widget *o, void *v)
{
	string oldname = m_PlayPause->tooltip ();

	if (m_Info.PAUSED)
	{
		m_PlayPause->label ("@||");
		m_PlayPause->tooltip ("Pause");
		ResumeAudio();
	}
	else
	{
		m_PlayPause->label ("@>");
		m_PlayPause->tooltip ("Play");
		PauseAudio();
	}
       // Play/Pause is a menu entry as well as a button.
       MenuRelabel (oldname, m_PlayPause->tooltip());
}

void SynthModular::cb_PlayPause (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_PlayPause_i (o, v);
}

// Reset

inline void SynthModular::cb_Reset_i (Fl_Widget *o, void *v)
{
	ResetAudio();
}

void SynthModular::cb_Reset (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_Reset_i (o, v);
}

//////////////////////////////////////////////////////////

inline void SynthModular::cb_NewComment_i(Fl_Button* o, void* v)
{
	AddComment(-1);
}

void SynthModular::cb_NewComment(Fl_Button* o, void* v)
{
	((SynthModular*)(o->parent()->user_data()))->cb_NewComment_i(o,v);
}

//////////////////////////////////////////////////////////

inline void SynthModular::cb_GroupTab_i(Fl_Tabs* o, void* v)
{
	m_GroupTab->redraw();
}

void SynthModular::cb_GroupTab(Fl_Tabs* o, void* v)
{
	((SynthModular*)(o->parent()->user_data()))->cb_GroupTab_i(o,v);
}

//////////////////////////////////////////////////////////

inline void SynthModular::cb_Connection_i(Fl_Canvas* o, void* v)
{
	CanvasWire *Wire=(CanvasWire*)v;
	map<int,DeviceWin*>::iterator si=m_DeviceWinMap.find(Wire->OutputID);

	if (si==m_DeviceWinMap.end())
	{
		char num[32];
		snprintf(num, sizeof(num), "%d",Wire->OutputID);
		SpiralInfo::Alert("Warning: Connection problem - can't find source "+string(num));

		return;
	}

	map<int,DeviceWin*>::iterator di=m_DeviceWinMap.find(Wire->InputID);

	if (di==m_DeviceWinMap.end())
	{
		char num[32];
		snprintf(num, sizeof(num),"%d",Wire->InputID);
		SpiralInfo::Alert("Warning: Connection problem - can't find destination "+string(num));

		return;
	}

	Sample *sample=NULL;

	if (si->second->m_Device->IsEventPort(false, Wire->OutputPort)
		!= di->second->m_Device->IsEventPort(true, Wire->InputPort))
		return;

	if (si->second->m_Device->IsEventPort(false, Wire->OutputPort))
	{
		di->second->m_Device->SetEventInput(Wire->InputPort, si->second->m_Device->GetEventOutput(Wire->OutputPort));

		return;
	}

	if (!si->second->m_Device->GetOutput(Wire->OutputPort,&sample))
	{
		char num[32];
		snprintf(num, sizeof(num), "%d,%d",Wire->OutputID,Wire->OutputPort);
		SpiralInfo::Alert("Warning: Connection problem - can't find source output "+string(num));

		return;
	}

#ifdef HAVE_LADSPA
	LADSPAPlugin *effect = dynamic_cast<LADSPAPlugin*>(si->second->m_Device);
	if (effect && !effect->HasEffect())
		sample = NULL;
#endif

	if (!di->second->m_Device->SetInput(Wire->InputPort,(const Sample*)sample))
	{
		char num[32];
		snprintf(num, sizeof(num), "%d,%d",Wire->InputID,Wire->InputPort);
		SpiralInfo::Alert("Warning: Connection problem - can't find source input "+string(num));

		return;
	}
}

void SynthModular::cb_Connection(Fl_Canvas* o, void* v)
{
	((SynthModular*)(o->user_data()))->cb_Connection_i(o,v);
}

//////////////////////////////////////////////////////////

inline void SynthModular::cb_Unconnect_i(Fl_Canvas* o, void* v)
{
	CanvasWire *Wire=(CanvasWire*)v;

	//cerr<<Wire->InputID<<" "<<Wire->InputPort<<endl;

	map<int,DeviceWin*>::iterator di=m_DeviceWinMap.find(Wire->InputID);

	if (di==m_DeviceWinMap.end())
	{
		//cerr<<"Can't find destination device "<<Wire->InputID<<endl;
		return;
	}

	SpiralPlugin *Plugin=di->second->m_Device;
	if (Plugin)
		Plugin->SetEventInput(Wire->InputPort,NULL);
	if (Plugin && !Plugin->SetInput(Wire->InputPort,NULL))
	{
		cerr<<"Can't find destination device's Input"<<endl;

		return;
	}
}

void SynthModular::cb_Unconnect(Fl_Canvas* o, void* v)
{
	((SynthModular*)(o->user_data()))->cb_Unconnect_i(o,v);
}

//////////////////////////////////////////////////////////

void SynthModular::cb_UpdatePluginInfo(int ID, void *PInfo)
{
	map<int,DeviceWin*>::iterator i=m_DeviceWinMap.find(ID);

	if (i!=m_DeviceWinMap.end())
	{
		DeviceGUIInfo Info=BuildDeviceGUIInfo(*((PluginInfo*)PInfo));

		StablePortLayout *stable = dynamic_cast<StablePortLayout*>((*i).second->m_Device);
		const StablePortLayout::WireRule wires = stable ? stable->Wires() : StablePortLayout::Dropped;
		vector<int> inputs, outputs;

		if (wires == StablePortLayout::Dropped)
			stable = NULL;

		for (int p=0; stable && p<(*i).second->m_DeviceGUI->GetInfo()->NumInputs; p++)
			inputs.push_back(stable->MovedInput(p));

		for (int p=0; stable && p<(*i).second->m_DeviceGUI->GetInfo()->NumOutputs; p++)
			outputs.push_back(stable->MovedOutput(p));

		(*i).second->m_DeviceGUI->SetupPorts(Info, false, stable != NULL, stable ? &inputs : NULL,
			stable ? &outputs : NULL, wires == StablePortLayout::Reconnected);
		(*i).second->m_DeviceGUI->redraw();
	}
}

//////////////////////////////////////////////////////////

static bool PatchFailure(const char *message, bool quiet)
{
	if (quiet)
		std::cerr << "SSM: " << message << std::endl;
	else
		fl_message("%s", message);
	return false;
}

bool SynthModular::LoadPatch(const char *fn, const char *branchId, bool quiet)
{
	std::stringstream packaged;
	std::string importedSource, error;
	std::string branch;
	SSMCompat::shared_ptr<Spiral::File::Project> project;
	std::string sidecars;
	Spiral::File::DocumentSection document;

	if (Spiral::File::Project::PathLooksLikePackage(fn))
	{
		project.reset(new Spiral::File::Project(fn));
		bool opened = (branchId && *branchId)
			? project->SwitchBranch(branchId, error)
			: project->OpenPackage("", error);

		if (!opened)
		{
			return PatchFailure(error.empty() ? "Error opening SSM Project" : error.c_str(), quiet);
		}

		if (project->Source().Empty() && !project->HasPatch())
		{
			return PatchFailure("This SSM Project has no patch in it.", quiet);
		}

		importedSource = project->Source().Bytes();
		branch = project->GetIdentity().ActiveBranchID;
		sidecars = project->SidecarDirectory();
		document = project->GetDocument();
	}
	else
	{
		if (!Spumoni::Path::ReadFile(fn, importedSource, error))
			return PatchFailure("Cannot open patch file", quiet);
	}

	packaged.str(importedSource);
	const std::string json = project.get() && project->HasPatch() ? project->Patch().Bytes() : JSONDocument(packaged);
	Spiral::Core::PatchDescription patch;

	// Only a patch in the old format is kept as what it was imported from.
	if (!project.get() && !json.empty())
		importedSource.clear();

	if (!json.empty() && !Spiral::File::PatchFile::ReadText(json, patch, error))
	{
		return PatchFailure(error.c_str(), quiet);
	}

	if (project.get() && !json.empty())
	{
		if (!project->ResolveSamples(patch, error))
			return PatchFailure(error.c_str(), quiet);

		Spiral::File::PatchFile::ApplySchema(project->Schema().Bytes(), patch);
	}

	Spiral::Core::PositionalReader *reader = NULL;
	if (json.empty())
	{
		reader = ContractReader();
		if (!reader || !reader->PrepareForLoad(importedSource, error))
			return PatchFailure(error.empty() ? "Cannot read positional contract" : error.c_str(), quiet);

		if (!reader->Complete())
		{
			ostringstream message;
			message << "Incomplete positional patch at byte " << reader->Remainder();
			if (!reader->Diagnostics().empty())
				message << ": " << reader->Diagnostics().back().message;
			return PatchFailure(message.str().c_str(), quiet);
		}

		packaged.clear();
		packaged.str(importedSource);
	}

	AudioTransportHub *hub = AudioTransportHub::Get();
	pthread_mutex_lock(&m_CycleLock);
	hub->BeginPatchReplacement();
	pthread_mutex_unlock(&m_CycleLock);

	m_FilePath=fn;
	m_BranchID=branch;
	ClearUp();
	if (project.get())
		m_SampleProjects.push_back(project);
	m_BranchDocument = !patch.Document.Empty();
	m_Document = m_BranchDocument ? patch.Document : document;
	m_ImportedSource.swap(importedSource);
	m_SavePointCount = project ? project->GetIdentity().Branches.size() : 0;
	m_ProjectMetadata = project.get() ? project->GetIdentity().ApplicationMetadata : string();

	if (m_Drawer)
		m_Drawer->Bind(&m_Document);

	bool applied = true;
	if (!json.empty())
		applied = Apply(patch, sidecars);
	else
		applied = !StreamPatchIn(packaged, false, sidecars, quiet, reader).fail();

	pthread_mutex_lock(&m_CycleLock);
	hub->EndPatchReplacement();
	pthread_mutex_unlock(&m_CycleLock);

	TITLEBAR=LABEL+" "+fn;
	m_TopWindow->label(TITLEBAR.c_str());
	return applied || PatchFailure("Could not apply patch", quiet);
}

bool SynthModular::SavePatch(const char *fn, bool quiet)
{
	if (Spiral::File::Project::PathLooksLikePackage(fn))
	{
		Spiral::File::Project project("");
		std::string error;

		if (!project.BeginSidecars(error))
		{
			return PatchFailure(error.c_str(), quiet);
		}

		Spiral::Core::PatchDescription patch;
		if (!::Describe(patch, *this, project.SidecarDirectory()))
			return PatchFailure("Could not write the patch sample files", quiet);

		for (size_t n = 0; n < m_SampleProjects.size(); ++n)
			project.IncludeLicenses(*m_SampleProjects[n]);
		if (!project.SetSamplePatch(patch, error))
		{
			return PatchFailure(error.c_str(), quiet);
		}

		project.Source().Set(m_ImportedSource);
		project.GetIdentity().ApplicationMetadata = m_ProjectMetadata;
		if (!m_BranchDocument)
			project.SetDocument(m_Document);

		if (!project.SaveAs(fn, error))
{
	return PatchFailure(error.empty() ? "Error saving SSM Project" : error.c_str(), quiet);
		}
	}
	else
	{
		return PatchFailure("Save As writes a project (.ssmp).", quiet);
	}

	m_FilePath = fn;
	m_BranchID.clear();
	TITLEBAR = LABEL + " " + fn;
	m_TopWindow->label(TITLEBAR.c_str());
	return true;
		// A fresh project, then SaveAs. Constructing on the destination
		// would treat a not-yet-opened package as the current file.
}


static std::string MenuLabel(const std::string &name)
{
	std::string label;

	for (size_t c = 0; c < name.size(); ++c)
	{
		if (name[c] == '/' || name[c] == '\\' || name[c] == '&')
			label += '\\';

		label += name[c];
	}

	return label;
}

void SynthModular::SaveBranch(bool ask)
{
	if (!Spiral::File::Project::PathLooksLikePackage(m_FilePath))
	{
		fl_message("Save As an SSM Project before saving a branch.");

		return;
	}

	Spiral::File::Project project(m_FilePath);
	std::string error;
	bool opened = m_BranchID.empty()
		? project.OpenPackage("", error)
		: project.SwitchBranch(m_BranchID, error);

	if (!opened)
	{
		fl_message("%s", error.empty() ? "Error opening SSM Project" : error.c_str());

	return;
	}

	const Spumoni::Identity &identity = project.GetIdentity();
	int choice = 2;

	if (ask)
	{
		choice = fl_choice("Save Patch", "Cancel", "Create New Save Point", "Replace Current Save Point");
		if (choice == 0)
			return;
	}

	bool replace = choice != 1;
	std::string name;

	if (!replace)
	{
		std::string suggested = Spumoni::Project::SuggestedSavePointName(identity);
		const char *entered = fl_input("Save Point Name", suggested.c_str());

		if (!entered)
			return;

		name = entered;
		if (name.find_first_not_of(" \t\r\n") == std::string::npos)
		{
			fl_message("A new save point needs a name.");

			return;
		}
	}
	else if (!identity.ActiveBranchName.empty())
		name = identity.ActiveBranchName;
	else
		name = project.BranchNameFromPath(m_FilePath);

	if (!project.BeginSidecars(error))
	{
		fl_message("%s", error.c_str());

		return;
	}

	Spiral::Core::PatchDescription patch;
	if (!::Describe(patch, *this, project.SidecarDirectory()))
	{
		fl_message("Could not write the patch sample files");
		return;
	}

	for (size_t n = 0; n < m_SampleProjects.size(); ++n)
		project.IncludeLicenses(*m_SampleProjects[n]);
	if (!project.SetSamplePatch(patch, error))
	{
		fl_message("%s", error.c_str());

		return;
	}

	project.Source().Set(m_ImportedSource);
	if (!m_BranchDocument)
		project.SetDocument(m_Document);

	if (!project.CreateSavePoint(name, replace, error))
	{
		fl_message("%s", error.empty() ? "Error saving SSM Project" : error.c_str());

		return;
	}

	m_BranchID = project.GetIdentity().ActiveBranchID;
	m_SavePointCount = project.GetIdentity().Branches.size();
	TITLEBAR = LABEL + " " + m_FilePath;
	m_TopWindow->label(TITLEBAR.c_str());
}

// Add another patch to this project as a branch of its own. Unlike a save
// point it descends from nothing here, so the two histories stay separate:
// that is what CreateSavePoint's independent flag writes.
inline void SynthModular::cb_ImportBranch_i (Fl_Widget *o, void *v)
{
	std::string error;

	// The menu item is greyed unless this is a saved package. The guard is
	// for a shortcut or a script arriving by another route.
	if (!Spiral::File::Project::PathLooksLikePackage(m_FilePath))
	{
		fl_message("Save this patch as an SSM Project before importing a branch.");

		return;
	}

	char *fn = fl_file_chooser ("Import a patch as a branch",
		"SSM Patches (*.{ssm,ssmp})\tSSM Project (*.ssmp)\tLegacy SSM (*.ssm)", NULL);

	if (!fn || *fn=='\0')
		return;

	const std::string sourcePath(fn);
	// Read what is being imported without touching the open patch: a package
	// contributes its active branch, a plain patch contributes its own text.
	Spiral::File::Project project(m_FilePath);

	if (!project.OpenPackage("", error))
	{
		fl_message("%s", error.empty() ? "Error opening SSM Project" : error.c_str());

		return;
	}

	std::string name = project.BranchNameFromPath(sourcePath);
	const char *entered = fl_input("Name for the imported branch:", name.c_str());

	if (!entered)
		return;

	name = entered;
	if (name.find_first_not_of(" \t\r\n") == std::string::npos)
	{
		fl_message("An imported branch needs a name.");

		return;
	}

	if (!project.ReadBranchContents(sourcePath, error)
		|| !project.CreateSavePoint(name, false, error, true))
	{
		fl_message("%s", error.empty() ? "Error importing branch" : error.c_str());

		return;
	}

	m_SavePointCount = project.GetIdentity().Branches.size();
}

void SynthModular::cb_ImportBranch(Fl_Widget* o, void* v)
{
	((SynthModular*)(v))->cb_ImportBranch_i(o,v);
}

inline void SynthModular::cb_SavePoints_i (Fl_Widget *o, void *v)
{
	if (!Spiral::File::Project::PathLooksLikePackage(m_FilePath))
	{
		fl_message("Open an SSM Project to browse save points.");

		return;
	}

	Spiral::File::Project project(m_FilePath);
	std::string error;

	if (!project.OpenPackage("", error))
	{
		fl_message("%s", error.empty() ? "Error opening SSM Project" : error.c_str());

		return;
	}

	const Spumoni::Identity identity = project.GetIdentity();

	if (identity.Branches.empty())
	{
		fl_message("Open an SSM Project to browse save points.");

		return;
	}

	std::string current = m_BranchID.empty() ? identity.ActiveBranchID : m_BranchID;
	Fl_Window dialog(550, 150, "Save Points");
	Fl_Box warning(10, 5, 530, 30, "Opening replaces unsaved changes in the current patch.");
	Fl_Choice points(20, 45, 510, 30);

	for (size_t i = 0; i < identity.Branches.size(); ++i)
	{
		std::string name = identity.Branches[i].Name;

		if (identity.Branches[i].ID == current)
			name += " (current)";

		points.add(MenuLabel(name).c_str());

		if (identity.Branches[i].ID == current)
			points.value((int)i);
	}

	Fl_Return_Button open(220, 100, 190, 30, "Open Save Point");
	Fl_Button cancel(420, 100, 110, 30, "Cancel");
	dialog.end();
	dialog.set_modal();
	dialog.show();
	bool accepted = false;

	while (dialog.shown())
	{
		Fl::wait();
		Fl_Widget *action;

		while ((action = Fl::readqueue()))
		{
			if (action == &open || action == &cancel || action == &dialog)
			{
				accepted = action == &open;
				dialog.hide();
			}
		}
	}

	if (!accepted || points.value() < 0)
		return;

	std::string id = identity.Branches[points.value()].ID;
	LoadPatch(m_FilePath.c_str(), id.c_str());
}

void SynthModular::cb_SavePoints (Fl_Widget *o, void *v)
{
	((SynthModular*)(o->user_data()))->cb_SavePoints_i (o, v);
}
