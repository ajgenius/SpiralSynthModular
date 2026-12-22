#include "KeyboardPlugin.h"
/*  SpiralPlugin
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

#include "KeyboardPluginGUI.h"
#include <FL/fl_draw.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Scroll.H>
#include <algorithm>

using namespace std;

static int NKEYS = 30;
static char KEYMAP[30]={'z','s','x','d','c','v','g','b','h','n','j','m','q',
						'2','w','3','e','r','5','t','6','y','7','u','i','9',
						'o','0','p','['};

static bool Black(int n)
{
	int Note=n%12;
	return Note==1 || Note==3 || Note==6 || Note==8 || Note==10;
}

class KeyboardKeys : public Fl_Group
{
public:
	KeyboardKeys(int x, int y, int w, int h) : Fl_Group(x,y,w,h) {}
	void draw()
	{
		clear_damage(FL_DAMAGE_ALL);
		Fl_Group::draw();
		((KeyboardPluginGUI*)user_data())->DrawKeyMap();
	}
};

////////////////////////////////////////////////////////////////////////

KeyboardPluginGUI::KeyboardPluginGUI(int w, int h,KeyboardPlugin *o,ChannelHandler *ch,const HostInfo *Info) :
SpiralPluginGUI(w,h,o,ch),
m_Last(-1),
m_Oct(4),
m_LitOct(-1),
m_ShownOct(4)
{
	Fl_Scroll *Scroll = new Fl_Scroll(2,20,w-4,h-20);
	m_Scroll = Scroll;
	Scroll->hscrollbar.slider(FL_PLASTIC_UP_BOX);
	Scroll->hscrollbar.color(FL_BACKGROUND_COLOR);

	int KeyWidth=10,Note,Pos=0,Count=0;

	int Whites=0;
	for (int n = 0; n < NUM_KEYS; n++)
		if (!Black(n))
			Whites++;
	Fl_Group *Group = new KeyboardKeys(0,20,Whites*KeyWidth,h-40);
	m_Keys = Group;
	Group->box(FL_FLAT_BOX);
	Group->user_data(this);
	Scroll->add(Group);

	for (int n=0; n<NUM_KEYS; n++)
	{
		m_Num[n]=n;

		Note = n%12;
		if (Note!=1 && Note!=3 && Note!=6 && Note!=8 && Note!=10)
		{
			Pos=Count*KeyWidth;
			Count++;
			m_Key[n] = new Fl_Button(Pos,20,KeyWidth,50,"");
			m_Key[n]->box(FL_THIN_UP_BOX);
			m_Key[n]->labelsize(10);
			m_Key[n]->when(FL_WHEN_CHANGED);

			if (Note==0)
			{
				int Num=n/12;
				sprintf(m_Label[n],"%d",Num);
				m_Key[n]->label(m_Label[n]);
				m_Key[n]->align(FL_ALIGN_BOTTOM|FL_ALIGN_INSIDE);
			}
			m_Key[n]->color(FL_WHITE);
			m_Key[n]->selection_color(FL_WHITE);
			m_Key[n]->callback((Fl_Callback*)cb_Key, &m_Num[n]);
			Group->add(m_Key[n]);
		}
	}

	Count=0;
	for (int n=0; n<NUM_KEYS; n++)
	{
		Note = n%12;
		if (Note==1 || Note==3 || Note==6 || Note==8 || Note==10)
		{
			m_Key[n] = new Fl_Button(Pos+5,20,KeyWidth,30,"");
			m_Key[n]->box(FL_THIN_UP_BOX);
			m_Key[n]->labelsize(10);
			m_Key[n]->when(FL_WHEN_CHANGED);
			m_Key[n]->color(FL_BLACK);
			m_Key[n]->selection_color(FL_BLACK);
			m_Key[n]->callback((Fl_Callback*)cb_Key, &m_Num[n]);
			Group->add(m_Key[n]);
		}
		else
		{
			Pos=Count*KeyWidth;
			Count++;
		}
	}
	Group->position(-100,20);
	Group->end();
	Scroll->end();
}

void KeyboardPluginGUI::Update()
{
	int Volume=0,Note=0,EventDevice=0;
	if (Fl::event_key(FL_F+1)) m_Oct=0;
	if (Fl::event_key(FL_F+2)) m_Oct=1;
	if (Fl::event_key(FL_F+3)) m_Oct=2;
	if (Fl::event_key(FL_F+4)) m_Oct=3;
	if (Fl::event_key(FL_F+5)) m_Oct=4;
	if (Fl::event_key(FL_F+6)) m_Oct=5;
	if (Fl::event_key(FL_F+7)) m_Oct=6;
	if (Fl::event_key(FL_F+8)) m_Oct=7;
	if (Fl::event_key(FL_F+9)) m_Oct=8;
	if (Fl::event_key(FL_F+10)) m_Oct=9;
	if (Fl::event_key(FL_F+11)) m_Oct=10;
	if (m_Oct!=m_ShownOct)
	{
		m_ShownOct=m_Oct;
		ShowOctave();
	}

	int  note=0;
	char KeyChar=0;
	bool KeyPressed=false;

	for (int key=0; key<NKEYS; key++)
	{
		KeyChar=KEYMAP[key];
		if ((m_Oct * 12) + note >= NUM_KEYS)
			break;

		// check if a key's been pressed
		if (Fl::event_key(KeyChar))
		{
			KeyPressed=true;

			Volume = 127;
			Note=(m_Oct*12)+note;
			if (m_Last!=Note)
			{
				if (m_Last!=-1)
				{
					// turn off the old one
					m_Key[m_Last]->value(0);
					m_Key[m_Last]->parent()->redraw();
					m_GUICH->SetCommand(KeyboardPlugin::NOTE_OFF);
					m_GUICH->Wait();
				}

				m_Last = Note;
				m_GUICH->Set("Note",Note);
				m_GUICH->SetCommand(KeyboardPlugin::NOTE_ON);
				m_Key[Note]->value(1);
				m_Key[m_Last]->parent()->redraw();
			}
		}
		else // it's not pressed down
		{
			//see if the note was pressed down last time
			Note=(m_Oct*12)+note;

			if (m_Last==Note)
			{
				m_Key[m_Last]->value(0);
				m_Key[m_Last]->parent()->redraw();
				m_GUICH->SetCommand(KeyboardPlugin::NOTE_OFF);
				m_Last=-1;
			}
		}
		note++;
	}

	Fl_Widget *Pointed=Fl::belowmouse();
	int Lit=Pointed && Pointed->inside(m_Keys) ? m_Oct : -1;
	if (Lit!=m_LitOct)
	{
		m_LitOct=Lit;
		for (int n=0; n<NUM_KEYS; n++)
		{
			Fl_Color Base=Black(n) ? FL_BLACK : FL_WHITE;
			bool Mapped=Lit>=0 && n>=Lit*12 && n<Lit*12+NKEYS;
			m_Key[n]->color(Mapped ? fl_color_average(FL_SELECTION_COLOR,Base,0.35f) : Base);
		}

		m_Keys->redraw();
	}
}

void KeyboardPluginGUI::ShowOctave()
{
	int X=m_Scroll->x()+Fl::box_dx(m_Scroll->box());
	int W=m_Scroll->w()-Fl::box_dw(m_Scroll->box())-(m_Scroll->scrollbar.visible() ? m_Scroll->scrollbar.w() : 0);
	int Move=m_Key[m_Oct*12]->x()-X;
	Move=max(Move,m_Keys->x()-X);
	Move=min(Move,m_Keys->x()+m_Keys->w()-(X+W));
	m_Scroll->scroll_to(m_Scroll->xposition()+Move,m_Scroll->yposition());
}

void KeyboardPluginGUI::DrawKeyMap()
{
	if (m_LitOct < 0)
		return;

	int First=m_LitOct*12, Last=min(NUM_KEYS-1,First+NKEYS-1);
	fl_color(FL_SELECTION_COLOR);
	fl_line_style(FL_SOLID,2);
	fl_rect(m_Key[First]->x()+1,m_Keys->y()+1,m_Key[Last]->x()+m_Key[Last]->w()-m_Key[First]->x()-2,m_Keys->h()-2);
	fl_line_style(0);
	for (int n=First; n<=Last; n++)
	{
		bool IsBlack=Black(n);
		char Letter[2]={KEYMAP[n-First],0};
		fl_font(FL_HELVETICA,IsBlack ? 8 : 9);
		fl_color(IsBlack ? FL_WHITE : fl_rgb_color(20,18,15));
		fl_draw(Letter,m_Key[n]->x(),m_Key[n]->y()+m_Key[n]->h()-(IsBlack ? 14 : 24),m_Key[n]->w(),12,FL_ALIGN_CENTER);
	}
}

void KeyboardPluginGUI::UpdateValues(SpiralPlugin *o)
{
	KeyboardPlugin *Plugin = (KeyboardPlugin*)o;
}
	
//// Callbacks ////
inline void KeyboardPluginGUI::cb_Key_i(Fl_Button* o, void* v) 
{ 
	int k=*(int*)(v);
	if (o->value()) 
	{
		m_GUICH->Set("Note",k);
		m_GUICH->SetCommand(KeyboardPlugin::NOTE_ON); 
	}
	else
	{
		m_GUICH->SetCommand(KeyboardPlugin::NOTE_OFF); 
	}
	parent()->redraw();
}
void KeyboardPluginGUI::cb_Key(Fl_Button* o, void* v) 
{ ((KeyboardPluginGUI*)(o->parent()->user_data()))->cb_Key_i(o,v);}

const string KeyboardPluginGUI::GetHelpText(const string &loc){
    return string("") 
	+ "This plugin provides you with a soft-keyboard if you don't have midi.\n"
	+ "You can either use the mouse to play the keyboard GUI, or it will also\n"
	+ "pick up PC keyboard presses in the ssm window.\n\n"
	+ "The keyboard map follows the SoundTracker standard - i.e:\n"
	+ "z=C4 s=C#4 x=D4 ... q=C5 2=C#5 w=D5...\n"
	+ "The function keys change the octave and scroll it into view.\n"
	+ "While the pointer is over the keys, the keys the PC keys play\n"
	+ "are lit and lettered with them.";
}

#include "SpiralIcon.xpm"

#include <config.h>

extern "C" {
const char *SpiralPlugin_GetHostVersion()
{
	return PACKAGE_VERSION;
}

const char *SpiralPlugin_GetHostABI()
{
	return SSM_HOST_ABI;
}


int SpiralPlugin_GetType()
{
	return SPIRAL_PLUGIN_TYPE_EDITOR;
}

int SpiralPlugin_GetID()
{
	return 40;
}

const char **SpiralPlugin_GetIcon()
{
	return SpiralIcon_xpm;
}

SpiralGUIType *SpiralPlugin_CreateGUI(SpiralPlugin *plugin)
{
	KeyboardPlugin *p = (KeyboardPlugin *)plugin;
	if (!p) return 0;
	return new KeyboardPluginGUI(p->GetPluginInfo().Width,
	p->GetPluginInfo().Height,
	p,p->GetChannelHandler(),p->GetHostInfo());
}

}
