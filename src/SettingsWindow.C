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

#include <stdio.h>
#include <FL/Fl_Box.H>
#include <FL/Fl_Pixmap.H>

#include "config.h"
#include "SettingsWindow.h"
#include "SpiralInfo.h"
#include "AudioBackend.h"
#include "MidiBackend.h"
#include "GUI/options.xpm"

// Each option row is 20px high. The panel is sized from the number of rows so
// that adding one does not mean adjusting every constant below by hand.
static const int OPTION_ROW = 20;

static int OptionRows()
{
#ifdef HAVE_JACK_CLIENT
	return 15;
#else
	return 12;
#endif
	// Show Menubar is offered everywhere now, so the count is the same.
}

static int OptionsHeight()
{
	return OptionRows() * OPTION_ROW;
}

// The rows sit below the icon block at 115, and the buttons below them.
static int PanelHeight()
{
	return 115 + OptionsHeight() + 40;
}

SettingsWindow::SettingsWindow() :
Fl_Double_Window(250,PanelHeight(),"SSM Options"),
m_App(NULL),
m_ShowMenuBar(NULL)
{
	color(SpiralInfo::GUICOL_Tool);
	box(FL_FLAT_BOX);

	Fl_Pixmap *Icon = new Fl_Pixmap(options_xpm);
	Fl_Box *IconBox = new Fl_Box(25,30,50,50,"");
	IconBox->image(Icon);

	Fl_Box *TextBox = new Fl_Box(180,10,50,20,"SpiralSynth Modular");
	TextBox->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
	TextBox = new Fl_Box(180,30,50,20,"Constructed by Dave Griffiths");
	TextBox->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
	TextBox->labelsize(10);
	TextBox = new Fl_Box(192,40,50,20,"dave@@pawfal.org");
	TextBox->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
	TextBox->labelsize(10);
	TextBox = new Fl_Box(180,50,50,20,"www.pawfal.org");
	TextBox->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
	TextBox->labelsize(10);
	TextBox = new Fl_Box(180,63,50,20,"We are the music makers");
	TextBox->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
	TextBox->labelsize(10);
	TextBox = new Fl_Box(180,73,50,20,"We are the dreamers of dreams");
	TextBox->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
	TextBox->labelsize(10);


	Fl_Group *OptionsGrp = new Fl_Group(5,95,240,OptionsHeight()+30,"");
	OptionsGrp->box(FL_FLAT_BOX);
	OptionsGrp->color(SpiralInfo::GUICOL_Button);

	m_Options = new Fl_Pack(5,115,230,OptionsHeight(),"Settings");
	m_Options->color(SpiralInfo::GUICOL_Button);
	OptionsGrp->add(m_Options);

	Fl_Box *Name;
	Fl_Pack *Line;

	char BufferSize[256];
	snprintf(BufferSize, sizeof(BufferSize), "%d",SpiralInfo::BUFSIZE);

	char FragmentSize[256];
	snprintf(FragmentSize, sizeof(FragmentSize), "%d",SpiralInfo::FRAGSIZE);

	char FragmentCount[256];
	snprintf(FragmentCount, sizeof(FragmentCount), "%d",SpiralInfo::FRAGCOUNT);

	char Samplerate[256];
	snprintf(Samplerate, sizeof(Samplerate), "%d",SpiralInfo::SAMPLERATE);


	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Buffer Size");
	Name->labelsize(10);
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Line->add(Name);
	m_BufferSize = new Fl_Int_Input(0,0,80,20,"");
	m_BufferSize->value(BufferSize);
	Line->add(m_BufferSize);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Fragment Size");
	Name->labelsize(10);
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Line->add(Name);
	m_FragmentSize = new Fl_Int_Input(0,0,80,20,"");
	m_FragmentSize->value(FragmentSize);
	Line->add(m_FragmentSize);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Fragment Count (-1 = auto)");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_FragmentCount = new Fl_Int_Input(0,0,80,20,"");
	m_FragmentCount->value(FragmentCount);
	Line->add(m_FragmentCount);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"SampleRate");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_Samplerate = new Fl_Int_Input(0,0,80,20,"");
	m_Samplerate->value(Samplerate);
	Line->add(m_Samplerate);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(0,0,95,20,"Engine format");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_EngineFormat = new Fl_Choice(0,0,135,20,"");
	m_EngineFormat->textsize(11);
	m_EngineFormat->add("Saved|Follow default backend");
	m_EngineFormat->value(SpiralInfo::FOLLOW_AUDIO_FORMAT ? 1 : 0);
	Line->add(m_EngineFormat);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(0,0,95,20,"Transport source");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_TransportSource = new Fl_Choice(0,0,135,20,"");
	m_TransportSource->textsize(11);
	m_TransportSource->add("Audio clock|JACK");
	m_TransportSource->value(SpiralInfo::JACK_TRANSPORT ? 1 : 0);
	Line->add(m_TransportSource);
	Line->end();
	m_Options->add(Line);

#ifdef HAVE_JACK_CLIENT
	Fl_Spinner **counts[] = { &m_JackSends, &m_JackReturns };
	const char *labels[] = { "New JACK sends", "New JACK returns" };
	const int values[] = { SpiralInfo::JACK_SENDS, SpiralInfo::JACK_RETURNS };

	for (int i = 0; i < 2; ++i)
	{
		Line = new Fl_Pack(0,0,100,20);
		Line->type(FL_HORIZONTAL);
		Name = new Fl_Box(0,0,135,20,labels[i]);
		Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
		Name->labelsize(10);
		Fl_Spinner *count = new Fl_Spinner(0,0,75,20);
		count->range(2, 64);
		count->value(values[i]);
		*counts[i] = count;
		Line->end();
		m_Options->add(Line);
	}

	Line = new Fl_Pack(0,0,100,20);
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(0,0,135,20,"Connect new JACK devices");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	m_JackAttach = new Fl_Choice(0,0,75,20);
	m_JackAttach->add("No|Yes");
	m_JackAttach->value(SpiralInfo::JACK_ATTACH);
	Line->end();
	m_Options->add(Line);
#endif

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Audio Client");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_AudioClient = new Fl_Choice(0,0,80,20,"");
	m_AudioClient->labelsize(10);
	m_AudioClient->tooltip("OutputPlugin backend");
	m_AudioClient->callback(cb_AudioClient, this);
	ListAudioClients();
	Line->add(m_AudioClient);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Output Device");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_OutputDevice = new Fl_Input(0,0,80,20,"");
	m_OutputDevice->value(SpiralInfo::OUTPUTFILE.c_str());
	Line->add(m_OutputDevice);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Midi Backend");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_MidiBackend = new Fl_Choice(0,0,80,20,"");
	m_MidiBackend->labelsize(10);
	m_MidiBackend->tooltip("MidiPlugin backend");
	ListMidiBackends();
	Line->add(m_MidiBackend);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Midi Device");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_MidiDevice = new Fl_Input(0,0,80,20,"");
	m_MidiDevice->value(SpiralInfo::MIDIFILE.c_str());
	Line->add(m_MidiDevice);
	Line->end();
	m_Options->add(Line);

	// View options. These change the canvas, not the audio path, and they are
	// not written to the resource file yet.
	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Curved Wires");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_CurvedWires = new Fl_Choice(0,0,80,20,"");
	m_CurvedWires->labelsize(10);
	m_CurvedWires->tooltip("Draw wires as curves, or as straight lines");
	m_CurvedWires->add("No");
	m_CurvedWires->add("Yes");
	m_CurvedWires->value(SpiralInfo::CURVEDWIRES ? 1 : 0);
	Line->add(m_CurvedWires);
	Line->end();
	m_Options->add(Line);

	Line = new Fl_Pack(0,0,100,20,"");
	Line->type(FL_HORIZONTAL);
	Name = new Fl_Box(55,0,150,20,"Show Menubar");
	Name->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	Name->labelsize(10);
	Line->add(Name);
	m_ShowMenuBar = new Fl_Choice(0,0,80,20,"");
	m_ShowMenuBar->labelsize(10);
	// Offered everywhere, not only where a system menu bar duplicates it:
	// the toolbar is never hidden and carries the Options button, so the
	// strip can always be asked back. What differs by platform is the
	// default, not whether the choice exists.
	m_ShowMenuBar->tooltip("Show the menu strip inside the window. The toolbar's Options button stays available either way");
	m_ShowMenuBar->add("No");
	m_ShowMenuBar->add("Yes");
	m_ShowMenuBar->value(SpiralInfo::SHOWMENUBAR ? 1 : 0);
	Line->add(m_ShowMenuBar);
	Line->end();
	m_Options->add(Line);

	m_Options->end();

	const int ButtonY = 115 + OptionsHeight() + 15;

	m_Save = new Fl_Button(140,ButtonY,50,20,"Save");
	m_Save->labelsize(10);
	m_Save->tooltip("Save these settings");
	m_Save->callback((Fl_Callback*)cb_Save);
	add(m_Save);

	m_Apply = new Fl_Button(195,ButtonY,50,20,"Apply");
	m_Apply->labelsize(10);
	m_Apply->tooltip("Some plugins may request to save data first");
	m_Apply->callback((Fl_Callback*)cb_Apply);
	add(m_Apply);

	end();
}

void SettingsWindow::show()
{
	ListAudioClients();
	ListMidiBackends();
	m_CurvedWires->value(SpiralInfo::CURVEDWIRES ? 1 : 0);

	if (m_ShowMenuBar)
		m_ShowMenuBar->value(SpiralInfo::SHOWMENUBAR ? 1 : 0);

	Fl_Double_Window::show();
}

void SettingsWindow::cb_AudioClient(Fl_Widget *, void *data)
{
	SettingsWindow *window = static_cast<SettingsWindow *>(data);
	if (const char *driver = window->m_AudioClient->text())
		window->m_OutputDevice->value(SpiralInfo::AudioDestination(driver).c_str());
}

// Every backend the registry knows, compiled in or loaded, the current
// one selected.
void SettingsWindow::ListAudioClients()
{
	m_AudioClient->clear();
	const std::vector<std::string> names = Spiral::Core::AudioBackendRegistry::Get()->Names();
	int active = 0;

	for (size_t n = 0; n < names.size(); ++n)
	{
		m_AudioClient->add(names[n].c_str());

		if (SpiralInfo::AUDIOCLIENT == names[n])
			active = n;
	}

	if (names.empty())
		m_AudioClient->add("none");

	m_AudioClient->value(active);
}

// As the audio list; "auto" is the empty preference, the first backend
// registered that is not the dummy.
void SettingsWindow::ListMidiBackends()
{
	m_MidiBackend->clear();
	m_MidiBackend->add("auto");
	const std::vector<std::string> names = Spiral::Core::MidiBackendRegistry::Get()->Names();
	int active = 0;

	for (size_t n = 0; n < names.size(); ++n)
	{
		m_MidiBackend->add(names[n].c_str());

		if (SpiralInfo::MIDIBACKEND == names[n])
			active = n+1;
	}

	m_MidiBackend->value(active);
}

SettingsWindow::~SettingsWindow()
{
}

#ifdef HAVE_JACK_CLIENT
void SettingsWindow::ReadJackDefaults()
{
	SpiralInfo::JACK_SENDS = int(m_JackSends->value());
	SpiralInfo::JACK_RETURNS = int(m_JackReturns->value());
	SpiralInfo::JACK_ATTACH = m_JackAttach->value() == 1;
}
#endif

inline void SettingsWindow::cb_Apply_i(Fl_Button* o, void* v)
{
#ifdef HAVE_JACK_CLIENT
	ReadJackDefaults();
#endif
	SpiralInfo::FOLLOW_AUDIO_FORMAT = m_EngineFormat->value() == 1;
	SpiralInfo::JACK_TRANSPORT = m_TransportSource->value() == 1;
	SpiralInfo::BUFSIZE=(int)atof(m_BufferSize->value());
	SpiralInfo::FRAGSIZE=(int)atof(m_FragmentSize->value());
	SpiralInfo::FRAGCOUNT=(int)atof(m_FragmentCount->value());
	SpiralInfo::SAMPLERATE=(int)atof(m_Samplerate->value());

	if (m_AudioClient->text())
		SpiralInfo::SetAudioRoute(m_AudioClient->text(), m_OutputDevice->value());
	SpiralInfo::MIDIBACKEND=m_MidiBackend->value() ? m_MidiBackend->text() : "";
	SpiralInfo::MIDIFILE=m_MidiDevice->value();
	SpiralInfo::CURVEDWIRES=m_CurvedWires->value()!=0;

	if (m_ShowMenuBar)
		SpiralInfo::SHOWMENUBAR=m_ShowMenuBar->value()!=0;

	assert(m_App);

	if (m_App)
	{
		m_App->UpdateHostInfo();
		m_App->ApplyViewOptions();
	}
}

void SettingsWindow::cb_Apply(Fl_Button* o, void* v)
{
	((SettingsWindow*)(o->parent()))->cb_Apply_i(o,v);
}

inline void SettingsWindow::cb_Save_i(Fl_Button* o, void* v)
{
#ifdef HAVE_JACK_CLIENT
	ReadJackDefaults();
#endif
	SpiralInfo::FOLLOW_AUDIO_FORMAT = m_EngineFormat->value() == 1;
	SpiralInfo::JACK_TRANSPORT = m_TransportSource->value() == 1;
	SpiralInfo::BUFSIZE=(int)atof(m_BufferSize->value());
	SpiralInfo::FRAGSIZE=(int)atof(m_FragmentSize->value());
	SpiralInfo::FRAGCOUNT=(int)atof(m_FragmentCount->value());
	SpiralInfo::SAMPLERATE=(int)atof(m_Samplerate->value());

	if (m_AudioClient->text())
		SpiralInfo::SetAudioRoute(m_AudioClient->text(), m_OutputDevice->value());
	SpiralInfo::MIDIBACKEND=m_MidiBackend->value() ? m_MidiBackend->text() : "";
	SpiralInfo::MIDIFILE=m_MidiDevice->value();
	// SavePrefs does not carry the view options yet; Save still applies them.
	SpiralInfo::CURVEDWIRES=m_CurvedWires->value()!=0;

	if (m_ShowMenuBar)
		SpiralInfo::SHOWMENUBAR=m_ShowMenuBar->value()!=0;

	if (m_App)
		m_App->ApplyViewOptions();

	SpiralInfo::Get()->SavePrefs();
}

void SettingsWindow::cb_Save(Fl_Button* o, void* v)
{
	((SettingsWindow*)(o->parent()))->cb_Save_i(o,v);
}
