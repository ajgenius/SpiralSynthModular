/*  SpiralSound
 *  Copyleft (C) 2000 David Griffiths <dave@pawfal.org>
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

#include "config.h"
#include <iostream>
#include <sstream>
#include <stdlib.h>
#include <string.h>
#include "FL/fl_draw.H"
#include "FL/fl_message.H"
#include "SpiralInfo.h"
#include "ApplicationPaths.h"
#include "Folder.h"
#include "SpiralSynthPluginLocation.h"


//#define DEBUG_CONFIG

float RandFloat (float s, float e)
{
	return s+((rand()%10000/10000.0)*(e-s));
}




string SpiralInfo::LOCALE      = "EN";
bool   SpiralInfo::FOLLOW_AUDIO_FORMAT = true;
bool   SpiralInfo::JACK_TRANSPORT = false;
int    SpiralInfo::JACK_SENDS = 4, SpiralInfo::JACK_RETURNS = 4;
bool   SpiralInfo::JACK_ATTACH = false;
int    SpiralInfo::BUFSIZE     = 512;
int    SpiralInfo::FRAGSIZE    = 256;
int    SpiralInfo::FRAGCOUNT   = 8;
int    SpiralInfo::SAMPLERATE  = 44100;
long   SpiralInfo::MAXSAMPLE   = 32767;
float  SpiralInfo::VALUECONV   = 1.0f/MAXSAMPLE;
bool   SpiralInfo::WANTMIDI    = false;
int    SpiralInfo::FILTERGRAN  = 50;
string SpiralInfo::AUDIOCLIENT = DEFAULT_OUTPUT_AUDIO_CLIENT;
string SpiralInfo::OUTPUTFILE  = "default";
map<string, string> SpiralInfo::AUDIO_DESTINATIONS;
string SpiralInfo::AudioDestination(const string &driver)
{
	if (driver == AUDIOCLIENT)
		return OUTPUTFILE;

	map<string, string>::const_iterator entry = AUDIO_DESTINATIONS.find(driver);
	return entry == AUDIO_DESTINATIONS.end() ? "default" : entry->second;
}

void SpiralInfo::SetAudioRoute(const string &driver, const string &destination)
{
	if (!AUDIOCLIENT.empty())
		AUDIO_DESTINATIONS[AUDIOCLIENT] = OUTPUTFILE;
	AUDIOCLIENT = driver;
	OUTPUTFILE = destination;
	AUDIO_DESTINATIONS[driver] = destination;
}

string SpiralInfo::MIDIFILE    = "/dev/midi";
// Empty: the first backend registered that is not the dummy.
string SpiralInfo::MIDIBACKEND = "";
int    SpiralInfo::POLY        = 1;
bool   SpiralInfo::USEPLUGINLIST = false;
unsigned SpiralInfo::GUI_COLOUR = 179;
unsigned SpiralInfo::SCOPE_BG_COLOUR = fl_rgb_color (20, 60, 20);
unsigned SpiralInfo::SCOPE_FG_COLOUR = fl_rgb_color (100, 200, 100);
unsigned SpiralInfo::SCOPE_SEL_COLOUR = FL_WHITE;
unsigned SpiralInfo::SCOPE_IND_COLOUR = fl_rgb_color (203, 255, 0);
unsigned SpiralInfo::SCOPE_MRK_COLOUR = fl_rgb_color (155, 155, 50);

// Wires have been curves since the canvas learnt fl_curve; the straight line
// is the option. Session only, as the comment in the header says.
bool   SpiralInfo::CURVEDWIRES = true;

// macOS puts the menu in the system menu bar at the top of the screen, so the
// strip inside the window is a second copy of it and starts hidden. Every
// other platform has nowhere else to put the menu.
#ifdef __APPLE__
bool   SpiralInfo::SHOWMENUBAR = false;
#else
bool   SpiralInfo::SHOWMENUBAR = true;
#endif

/*int SpiralInfo::GUICOL_Tool=179;
int SpiralInfo::GUICOL_Button=181;
int SpiralInfo::GUICOL_Canvas=181;
int SpiralInfo::GUICOL_Device=181;
int SpiralInfo::GUIDEVICE_Box=30;*/

int SpiralInfo::GUICOL_Tool=48;
int SpiralInfo::GUICOL_Button=42;
int SpiralInfo::GUICOL_Canvas=50;
int SpiralInfo::GUICOL_Device=52;
int SpiralInfo::GUIDEVICE_Box=30;

vector<string> SpiralInfo::PLUGINVEC;

string SpiralInfo::PLUGIN_PATH;

SpiralInfo* SpiralInfo::m_SpiralInfo=NULL;

SpiralInfo* SpiralInfo::Get()
{
	if (!m_SpiralInfo)
	{
		m_SpiralInfo = new SpiralInfo;
	}

	return m_SpiralInfo;
}

SpiralInfo::SpiralInfo():
m_Version(2)
{
	m_ResFileName = Spiral::Core::ApplicationPaths::Get()->SettingsFile();
	PLUGIN_PATH = PLUGIN_PATH_LOCATION;
}

void SpiralInfo::LoadPrefs()
{
     /* Missing AudioClient is how old version-2 files are distinguished
        from the multi-backend preference set. */
     AUDIOCLIENT.clear();
	AUDIO_DESTINATIONS.clear();

	string prefs, error;

	if (!Spumoni::Path::ReadFile(m_ResFileName, prefs, error))
	{
		cerr << "Creating " << m_ResFileName << endl;
		AUDIOCLIENT = DEFAULT_OUTPUT_AUDIO_CLIENT;

		if (AUDIOCLIENT != "oss" && OUTPUTFILE == "/dev/dsp")
			OUTPUTFILE = "default";

		SavePrefs ();

		return;
	}

	istringstream i (prefs);
	StreamInPrefs (i);

	if (AUDIOCLIENT.empty())
	{
		AUDIOCLIENT = DEFAULT_OUTPUT_AUDIO_CLIENT;
        /* /dev/dsp was the historical default, not necessarily an
           explicit user choice.  Do not feed that path to ALSA or
           PortAudio. */
        if (OUTPUTFILE == "/dev/dsp" && AUDIOCLIENT != "oss")
			OUTPUTFILE = "default";
	}
}

void SpiralInfo::SavePrefs()
{
	ostringstream o;
	StreamOutPrefs (o);

	string error;

	if (!Spumoni::Path::MakeDirectories(m_ResFileName, error) || !Spumoni::Path::WriteFile(m_ResFileName, o.str(), error))
		cerr << error << endl;
}

void SpiralInfo::StreamOutMainColourPrefs (ostream &s)
{
	s << "[MAIN COLOURS]" << endl;
	s << "ToolBoxColour     = " << GUICOL_Tool << endl;
	s << "ButtonColour      = " << GUICOL_Button << endl;
	s << "CanvasColour      = " << GUICOL_Canvas << endl;
	s << "DeviceColour      = " << GUICOL_Device << endl;
	s << "DeviceBoxType     = " << GUIDEVICE_Box << endl;

	s << endl; //section spacer
}

bool SpiralInfo::StreamInMainColourPrefs (istream &s, string &section, string &ident)
{
	char temp[256];
	bool result = false;

	/* just ignore if this isn't calling us */
	if (section == "MAIN COLOURS")
	{
		if (ident == "ToolBoxColour")
			s >> GUICOL_Tool;
		else if (ident == "ButtonColour")
			s >> GUICOL_Button;
		else if (ident == "CanvasColour")
			s >> GUICOL_Canvas;
		else if (ident == "DeviceColour")
			s >> GUICOL_Device;
		else if (ident == "DeviceBoxType")
			s >> GUIDEVICE_Box;
		else
			/* ignore idents that don't belong here/we don't know about */
			s >> temp;

		result = true;
	}

	return result;
}

void SpiralInfo::StreamOutDeviceColourPrefs (ostream &s)
{
	s << "[DEVICE COLOURS]" << endl;
	s << "GUIColour         = " << GUI_COLOUR << endl;
	s << "ScopeBGColour     = " << SCOPE_BG_COLOUR << endl;
	s << "ScopeFGColour     = " << SCOPE_FG_COLOUR << endl;
	s << "ScopeSelColour    = " << SCOPE_SEL_COLOUR << endl;
	s << "ScopeIndColour    = " << SCOPE_IND_COLOUR << endl;
	s << "ScopeMrkColour    = " << SCOPE_MRK_COLOUR << endl;

	s << endl; //section spacer
}

bool SpiralInfo::StreamInDeviceColourPrefs (istream &s, string &section, string &ident)
{
	char temp[256];
	bool result = false;

	/* just ignore if this isn't calling us */
	if (section == "DEVICE COLOURS")
	{
		if (ident == "GUIColour")
			s >> GUI_COLOUR;
		else if (ident == "ScopeBGColour")
			s >> SCOPE_BG_COLOUR;
		else if (ident == "ScopeFGColour")
			s >> SCOPE_FG_COLOUR;
		else if (ident == "ScopeSelColour")
			s >> SCOPE_SEL_COLOUR;
		else if (ident == "ScopeIndColour")
			s >> SCOPE_IND_COLOUR;
		else if (ident == "ScopeMrkColour")
			s >> SCOPE_MRK_COLOUR;
		else
			/* ignore idents that don't belong here/we don't know about */
			s >> temp;

		result = true;
	}

	return result;
}

void SpiralInfo::StreamOutAudioSettingsPrefs (ostream &s)
{
	s << "[AUDIO SETTINGS]" << endl;

	s << "JackSends = " << JACK_SENDS << endl;
	s << "JackReturns = " << JACK_RETURNS << endl;
	s << "JackAttach = " << JACK_ATTACH << endl;
	s << "JackTransport = " << JACK_TRANSPORT << endl;
	s << "FollowAudioFormat = " << FOLLOW_AUDIO_FORMAT << endl;
	s << "BufferSize        = " << BUFSIZE << endl;
	s << "FragmentSize      = " << FRAGSIZE << endl;
	s << "FragmentCount     = " << FRAGCOUNT << endl;
	s << "Samplerate        = " << SAMPLERATE << endl;
	s << "WantMidi          = " << WANTMIDI << endl;
	s << "FilterGranularity = " << FILTERGRAN << endl;
	s << "AudioClient       = " << AUDIOCLIENT << endl;
	s << "Output            = " << OUTPUTFILE << endl;
	for (map<string, string>::const_iterator i = AUDIO_DESTINATIONS.begin(); i != AUDIO_DESTINATIONS.end();
		++i)
		if (i->first != AUDIOCLIENT)
			s << "Output." << i->first << " = " << i->second << endl;
	s << "Midi              = " << MIDIFILE << endl;
	s << "MidiBackend       = " << MIDIBACKEND << endl;
	s << "UsePluginList     = " << USEPLUGINLIST << endl;
	s << "Polyphony         = " << POLY << endl;

	s << endl; //section spacer
}

bool SpiralInfo::StreamInAudioSettingsPrefs (istream &s, string &section, string &ident)
{
	char temp[256];
	bool result = false;

	/* just ignore if this isn't calling us */
	if (section == "AUDIO SETTINGS")
	{
		if (ident == "JackSends")
			s >> JACK_SENDS;
		else if (ident == "JackReturns")
			s >> JACK_RETURNS;
		else if (ident == "JackAttach")
			s >> JACK_ATTACH;
		else if (ident == "JackTransport")
			s >> JACK_TRANSPORT;
		else if (ident == "FollowAudioFormat")
			s >> FOLLOW_AUDIO_FORMAT;
		else if (ident == "BufferSize")
			s >> BUFSIZE;
		else if (ident == "FragmentSize")
			s >> FRAGSIZE;
		else if (ident == "FragmentCount")
			s >> FRAGCOUNT;
		else if (ident == "Samplerate")
			s >> SAMPLERATE;
		else if (ident == "WantMidi")
			s >> WANTMIDI;
		else if (ident == "FilterGranularity")
			s >> FILTERGRAN;
		else if (ident == "AudioClient")
			s >> AUDIOCLIENT;
		else if (ident == "Output" || ident.compare(0, 7, "Output.") == 0)
		{
			string &target = ident == "Output" ? OUTPUTFILE : AUDIO_DESTINATIONS[ident.substr(7)];
			std::getline(s, target);
			if (s && !s.eof()) s.unget();
			target.erase(0, target.find_first_not_of(" \t"));
			if (!target.empty() && target[target.size() - 1] == '\r')
				target.erase(target.size() - 1);
		}
		else if (ident == "Midi")
		{
			std::getline(s, MIDIFILE);

			if (s && !s.eof()) s.unget(); // as Output: a port name may have spaces
			const string::size_type first=MIDIFILE.find_first_not_of(" \t");
			MIDIFILE.erase(0,first==string::npos ? MIDIFILE.size() : first);
			const string::size_type last=MIDIFILE.find_last_not_of(" \t\r");
			MIDIFILE.erase(last==string::npos ? 0 : last+1);
		}
		else if (ident == "MidiBackend")
		{
			std::getline(s, MIDIBACKEND);

			if (s && !s.eof()) s.unget(); // as Output: the value may be empty
			const string::size_type first=MIDIBACKEND.find_first_not_of(" \t");
			MIDIBACKEND.erase(0,first==string::npos ? MIDIBACKEND.size() : first);
			const string::size_type last=MIDIBACKEND.find_last_not_of(" \t\r");
			MIDIBACKEND.erase(last==string::npos ? 0 : last+1);
		}
		else if (ident == "UsePluginList")
			s >> USEPLUGINLIST;
		else if (ident == "Polyphony")
			s >> POLY;
		else
			/* ignore idents that don't belong here/we don't know about */
			s >> temp;

		result = true;
	}

	return result;
}

/* Folders of the user's own, to look in before the ones that come with the
   program. A line is only written when it has something on it: the versions
   before this one read whatever is on the next line in place of nothing. */
static const struct {
	const char *Ident;
	Spiral::Core::ApplicationPaths::Kind Kind;
} PathPrefs[] = {
	{ "Plugins", Spiral::Core::ApplicationPaths::Plugins },
	{ "Panels", Spiral::Core::ApplicationPaths::Panels },
	{ "Icons", Spiral::Core::ApplicationPaths::Icons },
	{ "LADSPA", Spiral::Core::ApplicationPaths::LADSPA }
};

static const size_t PathPrefCount = sizeof(PathPrefs) / sizeof(PathPrefs[0]);

void SpiralInfo::StreamOutPathPrefs (ostream &s)
{
	bool any = false;

	for (size_t n = 0; n < PathPrefCount; ++n)
	{
		const string &folders = Spiral::Core::ApplicationPaths::Get()->Configured(PathPrefs[n].Kind);

		if (folders.empty())
			continue;

		if (!any)
			s << "[PATHS]" << endl;

		any = true;
		s << PathPrefs[n].Ident << string(18 - strlen(PathPrefs[n].Ident), ' ') << "= " << folders << endl;
	}

	if (any)
		s << endl; //section spacer
}

bool SpiralInfo::StreamInPathPrefs (istream &s, string &section, string &ident)
{
	if (section != "PATHS")
		return false;

	string folders;
	std::getline(s, folders);

	if (s && !s.eof())
		s.unget(); // as Output: a folder may have spaces

	const string::size_type first=folders.find_first_not_of(" \t");
	folders.erase(0,first==string::npos ? folders.size() : first);
	const string::size_type last=folders.find_last_not_of(" \t\r");
	folders.erase(last==string::npos ? 0 : last+1);

	for (size_t n = 0; n < PathPrefCount; ++n)
		if (ident == PathPrefs[n].Ident)
			Spiral::Core::ApplicationPaths::Get()->Configure(PathPrefs[n].Kind, folders);

	return true;
}

void SpiralInfo::StreamInPrefs (istream &s)
{
	// These lines are from SpiralInfo
	char temp[256];

	/* Sanity Explanation -
     		Historically the .spiralmodular was a loose ini
     		without sections, it looked like
     		
     		SpiralSound resource file
		Version		  = 1
		Locale		  = EN
     		BufferSize	  = 512
		FragmentSize	  = 512
		FragmentCount	  = -1
		Samplerate	  = 44100
		WantMidi	  = TRUE
		FilterGranularity = 50
		Output            = /dev/dsp
		Midi              = /dev/midi
		UsePluginList     = false
		Polyphony         = 1
		GUIColour         = 179
		ScopeBGColour     = 339481600
		ScopeFGColour     = 1690854400
		ScopeSelColour    = 255
		ScopeIndColour    = 3422486528
		ScopeMrkColour    = 2610639360
		ToolBoxColour     = 48
		ButtonColour      = 42
		CanvasColour      = 50
		DeviceColour      = 52
		DeviceBoxType     = 30
		PluginPath        = /usr/lib/SpiralPlugins/
		Plugins		  =
		end
		
		Where ScopeBGColour through ScopeMrkColour
		were new to Version 1
		
		It just presumed fixed order, and names.
		
		This was an unstable format, incapable of easy recovery
		So I changed it to a more full Ini, which would allow
		for missing lines, and missing sections, or for
		sections in a different order.
		
		Properly It still needs a better backend still, to get away
		from the >> temp, assumptions.
		
		It also needs a redone plugin section,
		as another ini section, name=name, or the like.
		
		Then you want to be able to get rid of that first bit
		SpiralSound resource file
		Version = #
		Locale = Locale
		
		Maybe, a simple XML file instead, peak first few values.
		if they are SpiralSound, its an old format, otherwise, its new.
	*/
	s >> temp >> temp >> temp;	//Eat "SpiralSound" "resource" "file"
	s >> temp >> temp >> m_Version;	//Eat "Version" "=", Read Version#, eg "2"
	s >> temp >> temp >> LOCALE;	//Eat "Locale" "=", Read Locale, eg "EN"

	switch (m_Version)
	{
		case 2:
		{
			char test;
			string section;

			/* skip next line, since this is just a spacer between file header
			    and the rest of the file config
			 */
			s.seekg (2, ios::cur );

			while (! s.eof () && ! s.fail() )
			{
				/* peek first char to find out if this is a delimiter line
				   a header line, or a regular section 
				*/
				test = s.peek();

				switch (test)
				{
					/* if the line starts with an open bracket just presume its a header */
					case '[':
					{
						/* skip open bracket */
						s.ignore(1);

						/* read header line up to close bracket or end of line */
						s.getline (temp, 256, ']');

						/* move to next line */
						s.seekg (1, ios::cur );

						/* assign current section string for easy testing */
						section = temp;
						cout << "at section " + section << endl;

						/* the plugins format is a bit odd so we 
						   do it all here at once mostly the same 
						   as the old way
						*/
						if (section == "PLUGINS")
						{
							s >> temp >> temp >> PLUGIN_PATH;
							s >> temp >> temp;

							string st;
							PLUGINVEC.clear();

							while (st!="end" && !s.eof())
							{
								s >> st;

								if (st!="end" && USEPLUGINLIST)
									PLUGINVEC.push_back (st);

								printf ( "loop\n" );
							}

							/* move to next line */
							s.seekg (1, ios::cur );
						}
					}
					break;

					case '\n':
					{
						/* skip this line, its just a spacer between section */
						s.seekg (1, ios::cur );
					}
					break;

					default:
					{
						string ident;
						s >> ident;//read in identifier name
						s >> temp;//skip "="

						/* Check to see if this a Audio Settings section */
						if (StreamInAudioSettingsPrefs(s, section, ident))
						{
#ifdef DEBUG_CONFIG
							cout << "successfully read " + section + ", " + ident << endl;
#endif
						}
						/* Check next to see if this a Main Colour section */
						else if (StreamInMainColourPrefs(s, section, ident))
						{
#ifdef DEBUG_CONFIG
							cout << "successfully read " + section + ", " + ident << endl;
#endif
						}
						/* Check next to see if this a Device Colour section */
						else if (StreamInDeviceColourPrefs(s, section, ident))
						{
#ifdef DEBUG_CONFIG
							cout << "successfully read " + section + ", " + ident << endl;
#endif
						}
						/* Check next to see if this is the Paths section */
						else if (StreamInPathPrefs(s, section, ident))
						{
#ifdef DEBUG_CONFIG
							cout << "successfully read " + section + ", " + ident << endl;
#endif
						}
						/* Ignore idents for sections that are invalid or we don't know about */
						else
						{
							s >> temp;
#ifdef DEBUG_CONFIG
							cout << "ignoring. don't know how to handle, " + section + ", " + ident << endl;
#endif
						}

						s.seekg (1, ios::cur );  //move to next line
					}
				}
			}
		}
		break;

		default: //old file fallback
		{
			s >> temp >> temp >> BUFSIZE;
			s >> temp >> temp >> FRAGSIZE;
			s >> temp >> temp >> FRAGCOUNT;
			s >> temp >> temp >> SAMPLERATE;

			s >> temp >> temp >> WANTMIDI;
			s >> temp >> temp >> FILTERGRAN;

			s >> temp >> temp >> OUTPUTFILE;
			s >> temp >> temp >> MIDIFILE;

			s >> temp >> temp >> USEPLUGINLIST;

			s >> temp >> temp >> POLY;

			if (m_Version>0)
			{
				s >> temp >> temp >> GUI_COLOUR;
				s >> temp >> temp >> SCOPE_BG_COLOUR;
				s >> temp >> temp >> SCOPE_FG_COLOUR;
				s >> temp >> temp >> SCOPE_SEL_COLOUR;
				s >> temp >> temp >> SCOPE_IND_COLOUR;
				s >> temp >> temp >> SCOPE_MRK_COLOUR;
			}

			s >> temp >> temp;
			s >> temp >> temp >> GUICOL_Tool;
			s >> temp >> temp >> GUICOL_Button;
			s >> temp >> temp >> GUICOL_Canvas;
			s >> temp >> temp >> GUICOL_Device;
			s >> temp >> temp >> GUIDEVICE_Box;
			s >> temp >> temp >> PLUGIN_PATH;
			s >> temp >> temp;

			string st;
			PLUGINVEC.clear();

			if (USEPLUGINLIST)
			{
				while (st!="end" && !s.eof())
				{
					s >> st;

					if (st!="end")
						PLUGINVEC.push_back (st);
				}
			}
		}
	}
	// Plugins install under the compiled versioned path. A PluginPath saved
	// before that layout is ignored. --PluginPath still overrides.
	PLUGIN_PATH = PLUGIN_PATH_LOCATION;
}

void SpiralInfo::StreamOutPrefs (ostream &s)
{
	s << "SpiralSound resource file" << endl << endl;
	s << "Version           = " << m_Version << endl;
	s << "Locale            = " << LOCALE << endl;

	s << endl; //section spacer

	/* Write Audio Settings section */
	StreamOutAudioSettingsPrefs(s);

	/* Write Main Colour section */
	StreamOutMainColourPrefs(s);

	/* Write Device Colour section */
	StreamOutDeviceColourPrefs(s);

	/* Write Paths section, when there are any */
	StreamOutPathPrefs(s);

	/* Write PLUGINS section
	
	   because of the plugin path output format it must always be appended with an "end" line,
	   and currently this MUST be the last thing in the file
	*/
	s << "[PLUGINS]" << endl;
	s << "PluginPath        = " << PLUGIN_PATH << endl;
	s << "PluginList        = " << endl;

	for (
			vector<string>::iterator i=PLUGINVEC.begin();
			i!=PLUGINVEC.end();
			i++
		)
	{
		s << *i << endl;
	}

	s << "end" << endl;
}

void SpiralInfo::Alert (string Text)
{
	// fl_message (Text.c_str());
	cerr << "Spiral alert: " << Text << endl;
}

void SpiralInfo::Log (string Text)
{
}
