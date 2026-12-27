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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <iostream>
#include <cstdlib>
#include <sys/stat.h>
#include <cstring>
#include <cstdio>
#include <strings.h>
#include <FL/Fl.H>
#include <FL/Fl_Tooltip.H>
#include <unistd.h>
#include <sys/time.h>
#include <sys/resource.h>

#include "SpiralSynthModular.h"
#include "AudioTransportHub.h"
#include "SpiralInfo.h"
#include "MacBundle.h"
#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>
#endif

pthread_t loopthread,watchdogthread;
SynthModular *synth;
static pthread_mutex_t audioStopMutex = PTHREAD_MUTEX_INITIALIZER;
static bool audioStopRequested = false;

static bool AudioStopRequested()
{
    pthread_mutex_lock(&audioStopMutex);
    bool stop = audioStopRequested;
    pthread_mutex_unlock(&audioStopMutex);
    return stop;
}

char watchdog_check = 1;
char gui_watchdog_check = 1;

int pthread_create_realtime (pthread_t *new_thread,
			 void *(*start)(void *), void *arg,
			 int priority);

bool CallbackOnly = false;
bool FIFO = false;
bool GUI = true;

/////////////////////////////////////////////////////////////

void *watchdog (void *arg)
{
	pthread_setcanceltype (PTHREAD_CANCEL_ASYNCHRONOUS, NULL);

	watchdog_check = 0;
	gui_watchdog_check = 0;

	while (1)
	{
		usleep (10000000);
		// gui watchdog goes off with modal dialog boxes
		if (watchdog_check == 0)// || gui_watchdog_check== 0)
		{
			cerr<<"ssm watchdog: timeout - killing ssm"<<endl;
			if (watchdog_check==0) cerr<<"diagnosis: audio hung?"<<endl;
			if (gui_watchdog_check==0) cerr<<"diagnosis: gui starved by audio"<<endl;
			exit (1);
		}
		watchdog_check = 0;
		gui_watchdog_check = 0;
	}
}

///////////////////////////////////////////////////////////////////////

void *audioloop(void* o)
{
	while(!AudioStopRequested())
	{
		// Update paces itself on the transport, or the platform clock when
		// no stream is open; there is nothing to sleep for here.
		synth->Update();
		watchdog_check = 1;
	}
	return NULL;
}

//////////////////////////////////////////////////////
#include "GraphSort.h"

int main(int argc, char **argv)
{
        srand(time(NULL));
	SpiralInfo::Get()->LoadPrefs();

	// get args
    string cmd_filename="";
    bool cmd_specd = false;
    string cmd_saveAs="";
	string cmd_pluginPath=SSMBundlePluginPath();
	// parse the args
    if (argc>1)
	{
		for (int a=1; a<argc; a++)
		{
#ifdef __APPLE__
			// Older Finder versions pass a process serial number at launch.
			if (!strncmp(argv[a], "-psn_", 5)) continue;
#endif
			if (!strcmp(argv[a],"--NoGUI")) GUI = false;
			else if (!strcmp(argv[a],"--Realtime")) FIFO = true;
			else if (!strcmp(argv[a],"-h"))
			{
				cout<<"usage: spiralsynthmodular [patch.ssm|patch.ssmp] [options]"<<endl<<endl
				<<"options list"<<endl
				<<"-h : help"<<endl
				<<"-v : print version"<<endl
				<<"--NoGUI : run without the GUI and play unless --SaveAs is given"<<endl
				<<"--Realtime : spawn audio thread with FIFO scheduling (run as root)"<<endl
				<<"--PluginPath <PATH> : look for plugins in the specified directory"<<endl
				<<"--SaveAs <FILE> : save the loaded patch to FILE without playback and exit"<<endl;
				exit(0);
			}
			else if (!strcmp(argv[a],"-v")) 
			{
				cout<<VER_STRING<<endl; exit(0);
			} 			
			else if (!strcmp(argv[a],"--PluginPath"))
			{
				a++;
				cmd_pluginPath=argv[a];
			}
			else if (!strcmp(argv[a],"--SaveAs"))
			{
				if (++a == argc || !*argv[a] || !strncmp(argv[a], "--", 2) || !cmd_saveAs.empty())
				{
					cerr << "--SaveAs needs one destination" << endl;
					return 1;
				}

				cmd_saveAs=argv[a];
			}
			else 
			{
				cmd_filename = argv[a];
				cmd_specd = true;
			}
		}
    }	
	
	// set some fltk defaults
	Fl_Tooltip::size(10);	
	Fl::visible_focus(false);
	Fl::visual(FL_DOUBLE|FL_RGB);
#if FL_API_VERSION >= 10400
	fl_contrast_mode(FL_CONTRAST_LEGACY);
#endif
#if !defined(__APPLE__) && !defined(_WIN32)
	{
		static const char *const Generic[3]={"sans","mono","serif"};
		static const char *const Face[3]={"Helvetica","Courier","Times"};
		static char Names[12][16];

		for (int font = 0; font < 12; font++)
		{
			const char *name=Fl::get_font(font);
			if (!name || !name[0] || strcasecmp(name + 1, Generic[font / 4]))
				continue;

			snprintf(Names[font],sizeof Names[font],"%c%s",name[0],Face[font/4]);
			Fl::set_font(font,Names[font]);
		}
	}
#endif

#ifdef __APPLE__
	// With "Prefer tabs" on, macOS folds every new window into a tab of
	// the main one: device help, the licence text, About. These are
	// windows of their own, so opt the application out, as the native
	// apps do with NSWindow.allowsAutomaticWindowTabbing. Through the
	// runtime, so this file stays C++ and the build stays as it is.
	((void (*)(id, SEL, BOOL))objc_msgSend)((id)objc_getClass("NSWindow"),
		sel_registerName("setAllowsAutomaticWindowTabbing:"), NO);
#endif
	
	const bool batch = !cmd_saveAs.empty();
	synth = new SynthModular(batch);

	synth->WantChrome(GUI);
	// setup the synth
	Fl_Window* win = synth->CreateWindow();
	
	// LADSPA plugins shipped with the application sit beside the device
	// plugins, under whichever root they were found in: a bundle resolves
	// that at runtime, an installed copy has it compiled in, and
	// --PluginPath overrides both.
	//
	// Ours goes on the front of the search path. LADSPAInfo keeps the first
	// instance of a duplicated plugin ID, and the copy shipped here is the
	// one this build was tested against; anything else the user has
	// installed still shows up behind it.
	//
	// An unset LADSPA_PATH does not mean there is nothing to keep: it means
	// LADSPAInfo would have scanned the two standard directories itself, so
	// putting only our own directory there would hide every system wide
	// plugin, including the four FFT ones this build leaves out when FFTW is
	// missing. The list matches the one LADSPAInfo assumes in that case
	// (LADSPAInfo.C, ScanPlugins); the host does not link LADSPAInfo, so it
	// cannot share the constant.
	{
		string root = cmd_pluginPath.empty() ? SpiralInfo::PLUGIN_PATH : cmd_pluginPath;
		if (!root.empty())
		{
			if (root[root.size()-1] != '/') root += '/';
			const string bundled = root + "ladspa";
			struct stat info;
			if (stat(bundled.c_str(), &info) == 0 && S_ISDIR(info.st_mode))
			{
				const char *existing = getenv("LADSPA_PATH");
				const string search = existing && *existing
				                    ? bundled + ":" + existing
				                    : bundled + ":/usr/lib/ladspa:/usr/local/lib/ladspa";
				setenv("LADSPA_PATH", search.c_str(), 1);
			}
		}
	}

	synth->LoadPlugins(cmd_pluginPath);
	win->xclass("");
	if (GUI) win->show(1, argv); // prevents stuff happening before the plugins have loaded
	
	if (batch)
	{
		const bool loaded = cmd_specd && synth->LoadPatch(cmd_filename.c_str(), NULL, true);
		if (!loaded)
			cerr << "Not saving " << cmd_saveAs << ": no complete patch was loaded" << endl;

		const bool saved = loaded && synth->SavePatch(cmd_saveAs.c_str(), true);
		delete synth;
		return saved ? 0 : 1;
	}

	// spawn the audio thread
	bool watchdogStarted = false;
	int audioError;
	if (FIFO) 
	{	
		watchdogStarted = (pthread_create_realtime(&watchdogthread,watchdog,NULL,sched_get_priority_max(SCHED_FIFO)) == 0);
		audioError = pthread_create_realtime(&loopthread,audioloop,NULL,sched_get_priority_max(SCHED_FIFO)-1);
	}
	else 
	{
		audioError = pthread_create(&loopthread,NULL,audioloop,NULL);
#ifdef __linux__
		// Reduce the priority of the gui. Only Linux keeps this to the calling
		// thread: anywhere else it would hold back the audio thread as well.
		if (setpriority(PRIO_PROCESS, 0, 20))
			cerr << "Could not set priority for GUI thread" << endl;
#endif
	}
	
	if (audioError != 0) {
		cerr << "Cannot start audio thread" << endl;
		if (watchdogStarted) {
			pthread_cancel(watchdogthread);
			pthread_join(watchdogthread, NULL);
		}
		delete synth;
		return 1;
	}

	// do we need to load a patch on startup? 
    if (cmd_specd) synth->LoadPatch(cmd_filename.c_str());        
	
	if (!GUI)
	{	
		// if there is no gui needed, there is nothing more to do here
		Fl::check();
		for (;;)
		{
			AudioTransportHub::ServiceConnections();
			usleep(10000);
		}
	}
	
    for (;;)
	{
    	if (!Fl::check()) break;    	
		synth->UpdatePluginGUIs(); // deletes any if necc
		// Menu state is GUI state. Update() runs on the audio thread, and
		// the macOS menu bar may only be touched from the main thread.
		synth->RefreshMenuState();
		usleep(10000);
		gui_watchdog_check=1;
  	}
	
	if (watchdogStarted) {
		pthread_cancel(watchdogthread);
		pthread_join(watchdogthread, NULL);
	}
	// Acknowledge the freeze while the engine can still service channels.
	synth->StopAudioForExit();
	pthread_mutex_lock(&audioStopMutex);
	audioStopRequested = true;
	pthread_mutex_unlock(&audioStopMutex);
	pthread_join(loopthread, NULL);
	delete synth;

	return 0;
}

// nicked from Paul Barton-Davis' Ardour code :)
int pthread_create_realtime (pthread_t *new_thread,
			 void *(*start)(void *), void *arg,
			 int priority)

{	
	pthread_attr_t *rt_attributes;
	struct sched_param *rt_param;
	int retval;

	rt_attributes = (pthread_attr_t *) malloc (sizeof (pthread_attr_t));
	rt_param = (struct sched_param *) malloc (sizeof (struct sched_param));

	pthread_attr_init (rt_attributes);

	if (seteuid (0)) {
		cerr << "Cannot obtain root UID for RT scheduling operations"
		      << endl;
		return -1;

	} else {

	    if (pthread_attr_setschedpolicy (rt_attributes, SCHED_FIFO)) {
		cerr << "Cannot set FIFO scheduling attributes for RT thread" << endl;

	    }
	    
	    if (pthread_attr_setscope (rt_attributes, PTHREAD_SCOPE_SYSTEM)) {
		cerr << "Cannot set scheduling scope for RT thread" << endl;

	    }
	    
	    rt_param->sched_priority = priority;
	    if (pthread_attr_setschedparam (rt_attributes, rt_param)) {
		cerr << "Cannot set scheduling priority for RT thread" << endl;

	    }
	}

	retval = pthread_create (new_thread, rt_attributes, start, arg);
	seteuid (getuid());

	return retval;
}
