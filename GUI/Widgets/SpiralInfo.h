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

#ifndef SpiralINFO
#define SpiralINFO

#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <stdlib.h>
#include "Sample.h"
using Spiral::Core::Sample;
using Spiral::Core::Linear;
using Spiral::Core::feq;

using namespace std;

// todo: better place for these util funcs
float RandFloat (float s=0.0f, float e=1.0f);

// Loads info from the resource file

class SpiralInfo
{
public:
	SpiralInfo();
	~SpiralInfo() {}
	void LoadPrefs();
	void SavePrefs();
	static void Alert (string Text);
	static void Log (string Text);
	static int    BUFSIZE;
	static bool   FOLLOW_AUDIO_FORMAT;
	static bool   JACK_TRANSPORT;
	static int    JACK_SENDS, JACK_RETURNS;
	static bool   JACK_ATTACH;
	static int    FRAGSIZE;
	static int    FRAGCOUNT;
	static int    SAMPLERATE;
	static long   MAXSAMPLE;
	static float  VALUECONV;
	static bool   WANTMIDI;
	static int    FILTERGRAN;
	static string AUDIOCLIENT;
	static string OUTPUTFILE;
	static map<string, string> AUDIO_DESTINATIONS;
	static string AudioDestination(const string &driver);
	static void SetAudioRoute(const string &driver, const string &destination);
	static string MIDIFILE;
	static string MIDIBACKEND;
	static bool   USEPLUGINLIST;
	static int    POLY;
	static string LOCALE;
	static unsigned GUI_COLOUR;
	static unsigned SCOPE_BG_COLOUR;
	static unsigned SCOPE_FG_COLOUR;
	static unsigned SCOPE_SEL_COLOUR;
	static unsigned SCOPE_IND_COLOUR;
	static unsigned SCOPE_MRK_COLOUR;

      // View options, held for the session only: LoadPrefs and SavePrefs do
      // not carry them yet, so they are back at their default each launch.
      static bool   CURVEDWIRES;
      // Whether the menu strip inside the window is shown. macOS has the menu
      // in the system menu bar either way, so the strip starts hidden there.
      static bool   SHOWMENUBAR;

	static SpiralInfo* Get();
	void SetColours();
	static string PLUGIN_PATH;
	static vector<string> PLUGINVEC;
	static int GUICOL_Tool;
	static int GUICOL_Button;
	static int GUICOL_Canvas;
	static int GUICOL_Device;
	static int GUIDEVICE_Box;

private:
	string m_ResFileName;
	int m_Version;
	static SpiralInfo *m_SpiralInfo;

	void StreamOutMainColourPrefs (ostream &s);
	bool StreamInMainColourPrefs (istream &s, string &section, string &ident);

	void StreamOutDeviceColourPrefs (ostream &s);
	bool StreamInDeviceColourPrefs (istream &s, string &section, string &ident);

	void StreamOutAudioSettingsPrefs (ostream &s);
	bool StreamInAudioSettingsPrefs (istream &s, string &section, string &ident);

	void StreamOutPathPrefs (ostream &s);
	bool StreamInPathPrefs (istream &s, string &section, string &ident);

	void StreamInPrefs (istream &s);
	void StreamOutPrefs (ostream &s);
};

#endif
