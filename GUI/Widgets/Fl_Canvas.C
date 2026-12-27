/*  Canvas Widget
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

#include <FL/fl_draw.H>
#include <FL/Fl_Input_.H>
#include <FL/Fl_Scroll.H>
#include "Fl_Canvas.h"
#include "Fl_DeviceGUI.h"
#include <algorithm>
#include <set>
#include <iostream>
#include <sstream>
#include "SpiralInfo.h"
#include <math.h>

// no of calls to handle when dragged, before the widget is redrawn
// to allow the wire (connection currently being made) to be redrawn
static const int UPDATE_TICKS = 5;

static Fl_DeviceGUI *AsDevice(Fl_Widget *w)
{
	return dynamic_cast<Fl_DeviceGUI*>(w);
}

static int Numbers[512];

////////////////////////////////////////////////////////////////////////

Fl_Canvas::Fl_Canvas(int x, int y, int w, int h, const char *name) :
Fl_Group(x,y,w,h,name),
m_Menu(NULL),
m_BG(NULL),
m_BGData(NULL),
cb_Connection(NULL),
cb_Unconnect(NULL),
cb_AddDevice(NULL),
cb_Rename(NULL),
cb_CutDeviceGroup(NULL),
cb_CopyDeviceGroup(NULL),
cb_PasteDeviceGroup(NULL),
cb_MergePatch(NULL),
cb_AboutPatch(NULL),
m_GraphLock(NULL),
m_CanPaste(false),
m_Selecting(false),
m_UpdateTimer(0)
{
	m_IncompleteWire.OutputID=-1;
	m_IncompleteWire.OutputPort=-1;
	m_IncompleteWire.OutputTerminal=false;
	m_IncompleteWire.InputID=-1;
	m_IncompleteWire.InputPort=-1;
	m_IncompleteWire.InputTerminal=false;
        for (int n=0; n<512; n++) Numbers[n]=n;
}

////////////////////////////////////////////////////////////////////////

Fl_Canvas::~Fl_Canvas()
{
	if (m_Menu) delete m_Menu;
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::draw()
{
	Fl_Widget*const* a = array();

  	if (damage() & ~FL_DAMAGE_CHILD) // redraw the entire thing:
	{
		if (m_BG)
		{
			int X=0,Y=0;
			while (Y<w())
			{
				while (X<h())
				{
					m_BG->draw(parent()->x()+X,parent()->y()+Y);
#if FL_MAJOR_VERSION == 1 && FL_MINOR_VERSION == 0
					X+=m_BG->w;
#else
					X+=m_BG->w();
#endif
				}
#if FL_MAJOR_VERSION == 1 && FL_MINOR_VERSION == 0
 				Y+=m_BG->h;
#else
				Y+=m_BG->h();
#endif
				X=0;
			}
		}
		else
		{
			draw_box();
		}

		// draw minimised modules first
   	 	for (int i=children(); i--;)
		{
   			Fl_Widget& o = **a++;
			Fl_DeviceGUI *device = AsDevice(&o);
			if (!device)
				continue;
			if (device->IsMinimised())
			{
   	 			draw_child(o);
   				draw_outside_label(o);

				std::vector<int>::iterator sel = std::find( m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(), device->GetID() );

				if (sel != m_Selection.m_DeviceIds.end())
				{
					fl_color(FL_YELLOW);
					fl_rect(o.x(), o.y(), o.w(), o.h());
				}
			}
		}

		DrawWires();

		// draw maximised modules on top of everything else
   	 	Fl_Widget*const* a = array();
		for (int i=children(); i--;)
		{
   			Fl_Widget& o = **a++;
			Fl_DeviceGUI *device = AsDevice(&o);
			if (!device)
				continue;
			if (!device->IsMinimised())
			{
   	 			draw_child(o);
   				draw_outside_label(o);

				std::vector<int>::iterator sel = std::find( m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(), device->GetID() );

				if (sel != m_Selection.m_DeviceIds.end())
				{
					fl_color(FL_YELLOW);
					fl_rect(o.x(), o.y(), o.w(), o.h());
				}
			}
		}
	}
	else // only redraw the children that need it:
	{
		for (int i = 0; i < children(); ++i)
		{
			Fl_DeviceGUI *below = AsDevice(child(i));
			if (!below || !below->damage() || !below->visible())
				continue;

			for (int j = i + 1; j < children(); ++j)
			{
				Fl_DeviceGUI *above = AsDevice(child(j));
				if (above && above->visible() && (below->IsMinimised() || !above->IsMinimised()) &&
				    above->x() < below->x() + below->w() && below->x() < above->x() + above->w() &&
				    above->y() < below->y() + below->h() && below->y() < above->y() + above->h() &&
				    fl_not_clipped(above->x(), above->y(), above->w(), above->h()))
					above->clear_damage(above->damage() | FL_DAMAGE_ALL);
			}
		}

		for (int i=children(); i--;)
		{
			Fl_Widget &o = **a++;
			Fl_DeviceGUI *device = AsDevice(&o);
			const bool drawn = o.damage() && o.visible();
			update_child(o);
			if (drawn && device
				&& std::find(m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(), device->GetID())
					   != m_Selection.m_DeviceIds.end())
			{
				fl_color(FL_YELLOW);
				fl_rect(o.x(), o.y(), o.w(), o.h());
			}
		}
  	}
	DrawSelection();
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::Poll()
{
	// bit of a workaround...
	if (UserMakingConnection()) m_UpdateTimer++;

	if (m_UpdateTimer>UPDATE_TICKS)
	{
		m_UpdateTimer=0;
		redraw();
	}
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::DrawSelection()
{
	if (m_Selecting)
	{
		int X, Y, W, H;

		fl_color(FL_YELLOW);

		X = min(m_StartSelectX, m_EndSelectX);
		Y = min(m_StartSelectY, m_EndSelectY);
		W = max(m_StartSelectX, m_EndSelectX) - X;
		H = max(m_StartSelectY, m_EndSelectY) - Y;

		fl_rect(X-1, Y-1, W+2, H+2);
	}
}

bool widget_intersects_rectangle (Fl_Widget* o, int X, int Y, int W, int H)
{
	int src1_x1=o->x(), src1_y1=o->y();
	int src1_x2=o->x()+o->w(), src1_y2=o->y()+o->h();

	int src2_x1=X, src2_y1=Y;
	int src2_x2=X+W, src2_y2=Y+H;

	int width=0, height=0;
	
	if (X < o->x())
	{
		src1_x1=X;
		src1_y1=Y;
		src1_x2=X+W;
		src1_y2=Y+H;

		src2_x1=o->x();
		src2_y1=o->y();
		src2_x2=o->w();
		src2_y2=o->h();
	}

	if (src2_x1 < src1_x2)
	{
		if (src1_x2 < src2_x2)
			width = src1_x2 - src2_x1;
		else
			width = src2_x2 - src2_x1;

		if (width == 0)
			return false;
		
		if (src2_y1 < src1_y1)
		{
			int tmp;

			tmp = src2_x1;
			src2_x1=src1_x1;
			src1_x1=tmp;

			tmp = src2_y1;
			src2_y1=src1_y1;
			src1_y1=tmp;

			tmp = src2_x2;
			src2_x2=src1_x2;
			src1_x2=tmp;
			
			tmp = src2_y2;
			src2_y2=src1_y2;
			src1_y2=tmp;

		}

		if (src2_y1 < src1_y2)
		{
			if (src1_y2 < src2_y2)
				height = src1_y2 - src2_y1;
			else
				height = src2_y2 - src2_y1;

			if (height == 0)
				return false;
			else
				return true;
		}
	}

	return false;
}

void Fl_Canvas::CalculateSelection()
{
	Fl_Widget*const* a = array();
	int X, Y, W, H;

	X = min(m_StartSelectX, m_EndSelectX);
	Y = min(m_StartSelectY, m_EndSelectY);
	W = max(m_StartSelectX, m_EndSelectX) - X;
	H = max(m_StartSelectY, m_EndSelectY) - Y;

	m_HaveSelection = false;
	m_Selection.Clear();

 	for (int i=0; i<children(); i++)
	{
		Fl_Widget& o = **a++;
		Fl_DeviceGUI *device = AsDevice(&o);
		if (!device)
			continue;
		if (widget_intersects_rectangle(device, X, Y, W, H))
		{
			m_HaveSelection = true;
			m_Selection.m_DeviceIds.push_back(device->GetID());
			device->SetOnDragCallback(cb_OnDrag_s, this);
		}
	}
}

void Fl_Canvas::DeleteSelection (void) {
     if (! m_HaveSelection) return;
     // show some warning here
     for (unsigned int i=0; i<m_Selection.m_DeviceIds.size(); i++) {
         int ID = m_Selection.m_DeviceIds[i];
         Fl_DeviceGUI* o = FindDevice(ID);
         if (o) Fl_DeviceGUI::Kill(o);
     }
     m_HaveSelection = false;
     m_Selection.Clear();
     redraw();
}

void Fl_Canvas::PopupEditMenu (Fl_Group *group) {
     m_Menu->value(0);
     group->add(m_Menu);
     Fl_Menu_Item *cut=(Fl_Menu_Item*)&(m_Menu->menu()[1]);
     Fl_Menu_Item *copy=(Fl_Menu_Item*)&(m_Menu->menu()[2]);
     Fl_Menu_Item *paste=(Fl_Menu_Item*)&(m_Menu->menu()[3]);
     Fl_Menu_Item *merge=(Fl_Menu_Item*)&(m_Menu->menu()[4]);
     Fl_Menu_Item *deleteitems=(Fl_Menu_Item*)&(m_Menu->menu()[5]);
     if ((cb_CopyDeviceGroup) && (m_HaveSelection)) copy->activate(); else copy->deactivate();
     if ((cb_CutDeviceGroup) && (m_HaveSelection)) cut->activate(); else cut->deactivate();
     if ((cb_PasteDeviceGroup) && (m_CanPaste)) paste->activate(); else paste->deactivate();
     if (m_HaveSelection) deleteitems->activate(); else deleteitems->deactivate();
     m_Menu->popup();
     group->remove(m_Menu);
}

void Fl_Canvas::AddPluginName (const string &s, int ID) {
     // There's a bug here, that there's no menu at all if no plugins are found
     // This isn't IMMEDIATELY important, as if you've no plugins - there's nothing to copy/paste/etc anyway.
     if (! (m_Menu)) {
        m_Menu = new Fl_Menu_Button (0, 0, 4, 4, NULL);
        // The canvas owns this popup even when another group is current.
        // PopupEditMenu attaches it only for the duration of popup().
        if (m_Menu->parent()) m_Menu->parent()->remove(m_Menu);
        m_Menu->type (Fl_Menu_Button::POPUP123);
        m_Menu->textsize (10);
        m_Menu->add ("Edit/Cut Currently Selected Devices", 0, (Fl_Callback*)cb_CutDeviceGroup, user_data());
        m_Menu->add ("Edit/Copy Currently Selected Devices", 0, (Fl_Callback*)cb_CopyDeviceGroup, user_data());
        m_Menu->add ("Edit/Paste Previously Copied Devices", 0, (Fl_Callback*)cb_PasteDeviceGroup, user_data(), FL_MENU_DIVIDER);
        m_Menu->add ("Edit/Merge Existing Patch", 0, (Fl_Callback*)cb_MergePatch, user_data(), FL_MENU_DIVIDER);
        m_Menu->add ("Edit/Delete Currently Selected Devices", 0, (Fl_Callback*)cb_DeleteDeviceGroup, this);
     }
     m_Menu->add (s.c_str(), 0, (Fl_Callback*)cb_AddDeviceFromMenu, &Numbers[ID]);
}

void Fl_Canvas::AddAboutPatch () {
     if (!m_Menu || !cb_AboutPatch) return;
     // The divider sits on the item before, which is the last top-level
     // entry: a submenu title. Flagging a title draws the line under its
     // whole group. Top level is depth 0, walking the flat array: a
     // submenu title opens a level and a null text closes one.
     int last = -1;
     int depth = 0;
     for (int item = 0; item < m_Menu->size(); item++) {
         const Fl_Menu_Item *entry = &(m_Menu->menu()[item]);
         if (!entry->text) { depth--; continue; }
         if (depth == 0) last = item;
         if (entry->flags & FL_SUBMENU) depth++;
     }
     if (last >= 0) ((Fl_Menu_Item*)&(m_Menu->menu()[last]))->flags |= FL_MENU_DIVIDER;
     m_Menu->add ("About Patch", 0, (Fl_Callback*)cb_AboutPatch, user_data());
}

void Fl_Canvas::StreamSelectionWiresIn(istream &s, std::map<int,int> NewDeviceIds, bool merge, bool paste)
{
	MapNewDeviceIds = NewDeviceIds;
	ReadWires(s, merge, paste);
}

std::map<int, std::vector<long> > Fl_Canvas::m_LoadedOutputPorts;

int Fl_Canvas::LoadedOutputPort(int fileID, int port)
{
	std::map<int, std::vector<long> >::const_iterator found = m_LoadedOutputPorts.find(fileID);
	if (found == m_LoadedOutputPorts.end() || port < 0 || (size_t)port >= found->second.size())
		return port;
	return (int)found->second[port];
}

bool Fl_Canvas::HasBothPorts(const CanvasWire &wire)
{
	Fl_DeviceGUI *source = FindDevice(wire.OutputID);
	Fl_DeviceGUI *destination = FindDevice(wire.InputID);

	return source && destination
		&& wire.OutputPort >= 0 && wire.OutputPort < source->GetInfo()->NumOutputs
		&& wire.InputPort >= 0 && wire.InputPort < destination->GetInfo()->NumInputs;
}

// An input takes one wire: of two a file sends there, the later is the one that was played.
bool Fl_Canvas::LaterWireTakes(const std::vector<CanvasWire> &wires, size_t n)
{
	const CanvasWire &wire = wires[n];

	for (size_t m = n + 1; m < wires.size(); ++m)
		if (wires[m].InputID == wire.InputID && wires[m].InputPort == wire.InputPort && HasBothPorts(wires[m]))
		{
			std::cerr << "SSM: Dropping wire "
				<< wire.OutputID << ":" << wire.OutputPort << " -> "
				<< wire.InputID << ":" << wire.InputPort
				<< "; a later wire goes to the same input.\n";
			return true;
		}

	return false;
}

void Fl_Canvas::ConnectLoadedWire(CanvasWire wire, int &lost)
{
	Fl_DeviceGUI *source = FindDevice(wire.OutputID);
	Fl_DeviceGUI *destination = FindDevice(wire.InputID);
	if (!HasBothPorts(wire))
	{
		std::cerr << "SSM: Skipping unavailable wire "
			<< wire.OutputID << ":" << wire.OutputPort << " -> "
			<< wire.InputID << ":" << wire.InputPort << ".\n";
		if (source && destination)
			++lost;
		return;
	}

	if (source->AddConnection(wire.OutputPort + source->GetInfo()->NumInputs) &&
	    destination->AddConnection(wire.InputPort))
	{
		m_WireVec.push_back(wire);
		cb_Connection(this, (void*)&wire);
		m_Graph.AddConnection(wire.OutputID, wire.OutputTerminal, wire.InputID, wire.InputTerminal);
	}
}

void Fl_Canvas::ReadWires(istream &s, bool merge, bool paste)
{
	int NumWires, lost = 0;
	if (!(s >> NumWires))
		return;

	const bool terminals = NumWires == -1;
	if (terminals)
	{
		int version;
		if (!(s >> version >> NumWires))
			return;
	}

	std::vector<CanvasWire> read;
	for (int n = 0; n < NumWires; ++n)
	{
		CanvasWire wire;
		int dummy;
		if (!paste && !merge && (s >> std::ws).eof())
		{
			std::cerr << "SSM: The file counts " << NumWires << " wires and holds " << n << ".\n";
			s.clear();
			break;
		}

		s >> wire.OutputID >> dummy >> wire.OutputPort;
		if (terminals)
			s >> wire.OutputTerminal;
		s >> wire.InputID >> dummy >> wire.InputPort;
		if (terminals)
			s >> wire.InputTerminal;
		if (!s)
			break;

		wire.OutputPort = LoadedOutputPort(wire.OutputID, wire.OutputPort);

		if (paste || merge)
		{
			map<int, int>::iterator input = MapNewDeviceIds.find(wire.InputID);
			map<int, int>::iterator output = MapNewDeviceIds.find(wire.OutputID);
			if (input != MapNewDeviceIds.end() && output != MapNewDeviceIds.end())
			{
				wire.InputID = input->second;
				wire.OutputID = output->second;
			}
		}

		read.push_back(wire);
	}

	std::set<int> connected;
	for (size_t n = 0; n < read.size(); ++n)
	{
		if (LaterWireTakes(read, n))
			continue;

		CanvasWire wire = read[n];
		map<pair<int, int>, int>::const_iterator amp = m_LoadedAmps.find(make_pair(wire.OutputID, wire.OutputPort));
		if (amp != m_LoadedAmps.end())
		{
			if (connected.insert(amp->second).second)
			{
				CanvasWire feed = wire;
				feed.InputID = amp->second;
				feed.InputPort = 0;
				feed.InputTerminal = false;
				ConnectLoadedWire(feed, lost);
			}

			wire.OutputID = amp->second;
			wire.OutputPort = 0;
			wire.OutputTerminal = false;
		}

		ConnectLoadedWire(wire, lost);
	}

	if (!paste && !merge && (NumWires < 0 || lost))
		s.setstate(std::ios::failbit);
}

void Fl_Canvas::StreamSelectionWiresOut(ostream &out)
{
	int total_wires = 0;
	ostringstream s;

	if (m_WireVec.size()>0)
		for(vector<CanvasWire>::iterator i=m_WireVec.begin();
			i!=m_WireVec.end(); i++)
		{
			std::vector<int>::iterator output = std::find( m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(), i->OutputID );
			std::vector<int>::iterator input = std::find( m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(), i->InputID );

			if ((input != m_Selection.m_DeviceIds.end()) && (output != m_Selection.m_DeviceIds.end()))
			{
				s<<i->OutputID<<" ";
				s<<0<<" ";
				s<<i->OutputPort<<" ";
				s<<i->OutputTerminal<<" ";
				s<<i->InputID<<" ";
				s<<0<<" ";
				s<<i->InputPort<<" ";
					s<<i->InputTerminal<<endl;

				total_wires += 1;
			}
		}

	// What is copied ends as a patch does, so it is read back by the same contract.
	out<<-1<<" "<<0<<" "<<total_wires<<endl<<s.str();
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::DrawWires()
{
        fl_line_style( FL_SOLID, 2 );

	for(vector<CanvasWire>::iterator i=m_WireVec.begin();
		i!=m_WireVec.end(); i++)
	{
		Fl_DeviceGUI* SourceDevice = FindDevice(i->OutputID);
		Fl_DeviceGUI* DestDevice   = FindDevice(i->InputID);

		if (!SourceDevice || !DestDevice)
		{
			SpiralInfo::Alert("Cant find source or dest device while drawing wires");
			return;
		}

         Fl_Color col = (Fl_Color) WIRE_COL0;
         switch (SourceDevice->GetPortType(i->OutputPort+SourceDevice->GetInfo()->NumInputs)) {
             case 0:     col = (Fl_Color) WIRE_COL0; break;
             case 1:     col = (Fl_Color) WIRE_COL1; break;
             case 2:     col = (Fl_Color) WIRE_COL2; break;
             case 3:     col = (Fl_Color) WIRE_COL3; break;
             case 4:     col = (Fl_Color) WIRE_COL4; break;
             default:    col = (Fl_Color) WIRE_COL0;
         }
         fl_color(col);

#ifdef NTK_MAJOR_VERSION
         fl_color( fl_color_add_alpha( fl_color(), 127 ) );
#endif

                double ep1_x, ep1_y, ep2_x, ep2_y,
                    ep1_mix_x,
                    ep1_new_x,
                    ep1_mid_x,
                    ep2_mid_x,
                    ep2_new_x,
                    ep1_mid_y,
                    ep2_mid_y;
                
                ep1_x = SourceDevice->GetPortX(i->OutputPort+SourceDevice->GetInfo()->NumInputs);
                
                ep1_y = SourceDevice->GetPortY(i->OutputPort+SourceDevice->GetInfo()->NumInputs);
                ep1_mid_y = ep1_y + 7.5;
                
                
                ep2_x = DestDevice->GetPortX(i->InputPort);
                ep2_y = DestDevice->GetPortY(i->InputPort);
                ep2_mid_y = 7.5 + ep2_y;
                
                ep1_mid_x = fabs(ep1_x-ep2_x)/2;
                ep1_new_x = ep1_x+ep1_mid_x;
                
                ep2_mid_x = fabs(ep1_x-ep2_x)/2;
                ep2_new_x = ep2_x-ep2_mid_x;

                // A curve by default; the straight line is the view option.
                if (SpiralInfo::CURVEDWIRES)
                {
                        fl_begin_line();

                        fl_curve( ep1_x, ep1_y, ep1_new_x, ep1_mid_y, ep2_new_x, ep2_mid_y, ep2_x, ep2_y );

                        fl_end_line();
                }
                else fl_line((int)ep1_x, (int)ep1_y, (int)ep2_x, (int)ep2_y);
	}

	DrawIncompleteWire();
        
        fl_line_style( FL_SOLID, 0 );
}

////////////////////////////////////////////////////////////////////////

bool Fl_Canvas::UserMakingConnection()
{
	return 	(m_IncompleteWire.InputID!=-1 || m_IncompleteWire.OutputID!=-1);
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::DrawIncompleteWire()
{
	// draw the wire we are currently connecting
	if(m_IncompleteWire.InputID!=-1)
	{
		Fl_DeviceGUI* Device = FindDevice(m_IncompleteWire.InputID);

		if (!Device)
		{
			SpiralInfo::Alert("Cant find source or dest device while drawing wires");
			return;
		}


        Fl_Color col = (Fl_Color) WIRE_COL0;
         switch (Device->GetPortType(m_IncompleteWire.InputPort)) {
             case 0:     col = (Fl_Color) WIRE_COL0; break;
             case 1:     col = (Fl_Color) WIRE_COL1; break;
             case 2:     col = (Fl_Color) WIRE_COL2; break;
             case 3:     col = (Fl_Color) WIRE_COL3; break;
             case 4:     col = (Fl_Color) WIRE_COL4; break;
             default:    col = (Fl_Color) WIRE_COL0;
         }
 		fl_color(col);

		fl_line(Device->GetPortX(m_IncompleteWire.InputPort),
				Device->GetPortY(m_IncompleteWire.InputPort),
				Fl::event_x(),
				Fl::event_y());
	}

	if(m_IncompleteWire.OutputID!=-1)
	{
		Fl_DeviceGUI* Device = FindDevice(m_IncompleteWire.OutputID);

		if (!Device)
		{
			SpiralInfo::Alert("Cant find source or dest device while drawing wires");
			return;
		}


        Fl_Color col = (Fl_Color) WIRE_COL0;
         switch (Device->GetPortType(m_IncompleteWire.OutputPort+Device->GetInfo()->NumInputs)) {
             case 0:     col = (Fl_Color) WIRE_COL0; break;
             case 1:     col = (Fl_Color) WIRE_COL1; break;
             case 2:     col = (Fl_Color) WIRE_COL2; break;
             case 3:     col = (Fl_Color) WIRE_COL3; break;
             case 4:     col = (Fl_Color) WIRE_COL4; break;
             default:    col = (Fl_Color) WIRE_COL0;
         }
 		fl_color(col);

		fl_line(Device->GetPortX(m_IncompleteWire.OutputPort+Device->GetInfo()->NumInputs),
				Device->GetPortY(m_IncompleteWire.OutputPort+Device->GetInfo()->NumInputs),
				Fl::event_x(),
				Fl::event_y());
	}
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::ClearIncompleteWire()
{
	// Turn off both ports
	if (m_IncompleteWire.OutputID!=-1)
	{
		FindDevice(m_IncompleteWire.OutputID)->RemoveConnection(m_IncompleteWire.OutputPort+FindDevice(m_IncompleteWire.OutputID)->GetInfo()->NumInputs);
	}

	if (m_IncompleteWire.InputID!=-1)
	{
		FindDevice(m_IncompleteWire.InputID)->RemoveConnection(m_IncompleteWire.InputPort);
	}
	m_IncompleteWire.Clear();
}

////////////////////////////////////////////////////////////////////////
//  Event handlers for the canvas and the deviceGUIs

int Fl_Canvas::handle (int event) {
    if (Fl_Group::handle (event)) return 1;
    if (event==FL_PUSH) {
       // Clicking away from a text box finishes typing in it.
       if (dynamic_cast<Fl_Input_*>(Fl::focus())) Fl::focus(window());
       ClearIncompleteWire();
       redraw();
       m_DragX=Fl::event_x();
       m_DragY=Fl::event_y();
    }
    if ((Fl::event_button() == 1) && ((Fl::event_state() & FL_SHIFT) != 0) && ((Fl::event_state() & FL_CTRL) == 0)) {
       // Shift-left-drag on empty canvas selects a group of devices.
       if (event==FL_PUSH) {
          if (m_HaveSelection) {
             m_Selection.Clear();
             m_HaveSelection = false;
          }
          m_Selecting = true;
          m_StartSelectX=Fl::event_x();
          m_StartSelectY=Fl::event_y();
          m_EndSelectX=Fl::event_x();
          m_EndSelectY=Fl::event_y();
          ClearIncompleteWire();
          redraw();
          m_DragX=Fl::event_x();
          m_DragY=Fl::event_y();
       }
       if ((event==FL_DRAG) && m_Selecting) {
          m_EndSelectX = Fl::event_x();
          m_EndSelectY = Fl::event_y();
          Fl_Scroll* scroll = (Fl_Scroll *)parent();
          int newx = 0, xp = scroll->xposition();
          int newy = 0, yp = scroll->yposition();
          if ((m_EndSelectX < m_StartSelectX) && ((m_EndSelectX - x() - xp) <= 15))
             newx = 10;
          if ((m_EndSelectY < m_StartSelectY) && ((m_EndSelectY - y() - yp) <= 15))
             newy = 10;
          if ((m_EndSelectX > m_StartSelectX) && ((scroll->x() + scroll->w() - m_EndSelectX - 15) <= 15))
             newx = -10;
          if ((m_EndSelectY > m_StartSelectY) && ((scroll->y() + scroll->h() - m_EndSelectY - 15) <= 5))
             newy = -10;
          if ((newx!=0) || (newy!=0)) {
             position(x()+newx,y()+newy);
             m_StartSelectX += newx;
             m_StartSelectY += newy;
          }
          m_DragX=Fl::event_x();
          m_DragY=Fl::event_y();
          redraw();
       }
       if ((event==FL_RELEASE) && m_Selecting) {
          m_Selecting = false;
          if ((m_EndSelectX != m_StartSelectX) && (m_EndSelectY != m_StartSelectY))
             CalculateSelection();
          redraw();
       }
    }
    if ((Fl::event_button() == 2) || ((Fl::event_button() == 1) && ((Fl::event_state() & (FL_SHIFT | FL_CTRL)) == 0))) {
       // Plain left-drag or middle-drag on empty canvas pans the canvas.
       if (event==FL_PUSH) {
          ClearIncompleteWire();
          redraw();
          m_DragX=Fl::event_x();
          m_DragY=Fl::event_y();
       }
       if (event==FL_DRAG) {
          position (x() + (Fl::event_x() - m_DragX), y() + (Fl::event_y() - m_DragY));
          m_DragX=Fl::event_x();
          m_DragY=Fl::event_y();
          redraw();
       }
    }
    if ((Fl::event_button() == 3) || ((Fl::event_button() == 1) && ((Fl::event_state() & FL_CTRL) != 0))) {
       // Right-Click (or Ctrl-click for the M.B.C.)
       // Pop-up Edit/Plugins menu
       if (event==FL_PUSH) {
          m_x=Fl::event_x();
          m_y=Fl::event_y();
          PopupEditMenu (this);
       }
    }
    return 1;
}

void Fl_Canvas::cb_OnDrag_s (Fl_Widget* widget, int x, int y, void* data) {
     ((Fl_Canvas *)data)->cb_OnDrag_i (widget, x, y);
}

inline void Fl_Canvas::cb_OnDrag_i (Fl_Widget* widget, int xoffset, int yoffset) {
       if ((widget) && (widget->parent())) {
          int moved_device_id = ((Fl_DeviceGUI*)(widget->parent()))->GetID();
          if (m_HaveSelection &&
              std::find(m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(),
                        moved_device_id) != m_Selection.m_DeviceIds.end()) {
             for (unsigned int i=0; i<m_Selection.m_DeviceIds.size(); i++) {
                 int ID = Selection().m_DeviceIds[i];
                 Fl_Widget *o = FindDevice(ID);
                 if ((o) && (m_Selection.m_DeviceIds[i] != moved_device_id)) {
                    o->position (o->x() + xoffset, o->y() + yoffset);
                 }
             }
          }
       }
       return;
}

void Fl_Canvas::cb_OnDragClick_s (Fl_Widget* widget, int event, int button, int shift_state, void* data) {
     ((Fl_Canvas *)data)->cb_OnDragClick_i (widget, event, button, shift_state);
}

inline void Fl_Canvas::cb_OnDragClick_i(Fl_Widget* widget, int event, int button,int shift_state) {
       if (!widget || !widget->parent() || button != 1) return;
       if (event == FL_RELEASE) {
          // A plain gesture keeps the group until movement has finished.
          if ((shift_state & (FL_SHIFT | FL_CTRL)) == 0) {
             m_Selection.Clear();
             m_HaveSelection = false;
             redraw();
          }
          return;
       }
       if (event != FL_PUSH) return;


       int ID = ((Fl_DeviceGUI*)widget->parent())->GetID();
       std::vector<int>::iterator device_iter = std::find(
           m_Selection.m_DeviceIds.begin(), m_Selection.m_DeviceIds.end(), ID);
       if ((shift_state & FL_SHIFT) != 0) {
          // Shift adds before dragging, including when this item is already selected.
          if (device_iter == m_Selection.m_DeviceIds.end())
             m_Selection.m_DeviceIds.push_back(ID);
       }
       else if ((shift_state & FL_CTRL) != 0) {
          // Retain the existing Ctrl-click selection toggle.
          if (device_iter == m_Selection.m_DeviceIds.end())
             m_Selection.m_DeviceIds.push_back(ID);
          else
             m_Selection.m_DeviceIds.erase(device_iter);
       }
       // Plain press neither selects an item nor clears the existing group.
       m_HaveSelection = !m_Selection.m_DeviceIds.empty();
       redraw();
}

////////////////////////////////////////////////////////////////////////

// The audio thread runs the devices in the order the graph gives, and reads
// their inputs, so a wire goes on or off between its cycles.
void Fl_Canvas::LockGraph()
{
	if (m_GraphLock)
		pthread_mutex_lock(m_GraphLock);
}

void Fl_Canvas::UnlockGraph()
{
	if (m_GraphLock)
		pthread_mutex_unlock(m_GraphLock);
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::PortClicked(Fl_DeviceGUI* Device, int Type, int Port, bool Value)
{
	if(Value) // Turned on the port
	{
		if(m_IncompleteWire.InputID==-1 || m_IncompleteWire.OutputID==-1)
		{
			if (Type==Fl_DeviceGUI::OUTPUT)
			{
				// make sure we don't make a output->output connection
				if (m_IncompleteWire.OutputID==-1)
				{
					m_IncompleteWire.OutputPort=Port;
					m_IncompleteWire.OutputID=Device->GetID();
					m_IncompleteWire.OutputTerminal=Device->IsTerminal();
				}
				else
				{
					ClearIncompleteWire();
				}
			}
			else
			{
				// make sure we don't make a input->input connection
				if (m_IncompleteWire.InputID==-1)
				{
					m_IncompleteWire.InputPort=Port;
					m_IncompleteWire.InputID=Device->GetID();
					m_IncompleteWire.InputTerminal=Device->IsTerminal();
				}
				else
				{
					ClearIncompleteWire();
				}
			}

			// if both have now been set...
			if (m_IncompleteWire.InputID!=-1 && m_IncompleteWire.OutputID!=-1)
			{
				m_WireVec.push_back(m_IncompleteWire);

				// send the connect callback
				LockGraph();
				cb_Connection(this,(void*)&m_IncompleteWire);
				m_Graph.AddConnection(m_IncompleteWire.OutputID,m_IncompleteWire.OutputTerminal,
									  m_IncompleteWire.InputID,m_IncompleteWire.InputTerminal);
				UnlockGraph();

				// Turn on both ports
				Fl_DeviceGUI* ODGUI = FindDevice(m_IncompleteWire.OutputID);
				ODGUI->AddConnection(m_IncompleteWire.OutputPort+ODGUI->GetInfo()->NumInputs);

				Fl_DeviceGUI* IDGUI = FindDevice(m_IncompleteWire.InputID);
				IDGUI->AddConnection(m_IncompleteWire.InputPort);

				m_IncompleteWire.Clear();

				redraw();
			}
		}
	}
	else // Turned off the port
	{
		// Find connections using this port
		bool Found=true;

		while (Found)
		{
			Found=false;

			for(vector<CanvasWire>::iterator i=m_WireVec.begin();
				i!=m_WireVec.end(); i++)
			{
				if ((Type==Fl_DeviceGUI::OUTPUT && i->OutputID==Device->GetID() && i->OutputPort==Port) ||
					(Type==Fl_DeviceGUI::INPUT && i->InputID==Device->GetID() && i->InputPort==Port))
				{
					// Turn off both ports
					Fl_DeviceGUI* ODGUI = FindDevice(i->OutputID);
					ODGUI->RemoveConnection(i->OutputPort+ODGUI->GetInfo()->NumInputs);

					Fl_DeviceGUI* IDGUI = FindDevice(i->InputID);
					IDGUI->RemoveConnection(i->InputPort);

					// send the unconnect callback
					LockGraph();
					cb_Unconnect(this,(void*)&(*i));
					m_Graph.RemoveConnection(i->OutputID,i->InputID);
					UnlockGraph();

					// Remove the wire
					m_WireVec.erase(i);

					Found=true;
					break;
				}
			}
		}

		redraw();

		// Clear the current m_Selection
		m_IncompleteWire.Clear();
	}
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::ClearConnections(Fl_DeviceGUI* Device)
{
	PruneConnections(Device, 0, 0);
}

void Fl_Canvas::PruneConnections(Fl_DeviceGUI* Device, int inputs, int outputs)
{
	bool removedall=false;

	//make sure we don't leave a dangling incomplete wire this will cause errors/seg-faults
	if (UserMakingConnection() && Device && ((Device->GetID() == m_IncompleteWire.OutputID) ||
		(Device->GetID() == m_IncompleteWire.InputID)))
	{
		ClearIncompleteWire();
	}

	while (!removedall)
	{
		removedall=true;

		for (vector<CanvasWire>::iterator i=m_WireVec.begin();
			 i!=m_WireVec.end(); i++)
		{
			if ((i->OutputID==Device->GetID() && i->OutputPort>=outputs) ||
			    (i->InputID==Device->GetID() && i->InputPort>=inputs))
			{
				// Turn off both ports. A missing end must not crash the delete.
				Fl_DeviceGUI *source = FindDevice(i->OutputID);
				Fl_DeviceGUI *dest = FindDevice(i->InputID);
				if (source)
					source->RemoveConnection(i->OutputPort+source->GetInfo()->NumInputs);
				if (dest)
					dest->RemoveConnection(i->InputPort);

				// send the unconnect callback
				LockGraph();
				cb_Unconnect(this,(void*)&(*i));
				m_Graph.RemoveConnection(i->OutputID,i->InputID);
				UnlockGraph();

				m_WireVec.erase(i);
				removedall=false;
				break;
			}
		}
	}
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::RestorePortConnections(Fl_DeviceGUI* Device)
{
	// Only this device's buttons were rebuilt; peer counts are still intact.
	for (vector<CanvasWire>::const_iterator i=m_WireVec.begin(); i!=m_WireVec.end(); ++i)
	{
		if (i->InputID==Device->GetID()) Device->AddConnection(i->InputPort);
		if (i->OutputID==Device->GetID())
			Device->AddConnection(Device->GetInfo()->NumInputs+i->OutputPort);
	}
}

void Fl_Canvas::RemoveDevice(Fl_DeviceGUI* Device)
{
	ClearConnections(Device);
	remove(Device);
	redraw();
}

////////////////////////////////////////////////////////////////////////

void Fl_Canvas::Clear()
{
	m_Graph.Clear();

	int kids=children();

	for(int n=0; n<kids; n++)
	{
		remove(child(0));
	}

	m_WireVec.clear();
	redraw();
}

// A patch is laid out at the window coordinates its devices were saved at,
// so where they land on the canvas depends on where the view is when they
// are placed. Before a patch, the view goes back to where a fresh window
// starts, the middle of the canvas at its top left: the same patch then
// lands at the same offsets every time, and a view left far to one side by
// the last patch cannot push the next one over the canvas's edge, where
// the scroll cannot reach it and nothing is drawn.
void Fl_Canvas::ResetView()
{
	Fl_Scroll *scroll = dynamic_cast<Fl_Scroll*>(parent());

	if (!scroll) return;

	const int DesiredX = scroll->x() - w() / 2;
	const int DesiredY = scroll->y() - h() / 2;

	// The displacement, as CenterPatch asks for it.
	scroll->scroll_to(scroll->xposition() + x() - DesiredX,
	                  scroll->yposition() + y() - DesiredY);
}

// A patch carries the window coordinates its devices were saved at, which say
// nothing about where the view is now. Centering moves the view, never the
// devices: the canvas is one big widget inside a scroll, so this is a scroll.
void Fl_Canvas::CenterPatch()
{
	Fl_Scroll *scroll = dynamic_cast<Fl_Scroll*>(parent());

	if (!scroll || !children()) return;

	// Offsets inside the canvas, not window coordinates. Scrolling moves the
	// canvas and every device on it together, so these differences read the
	// same before and after the first draw, and they are what scroll_to
	// takes. Asking the scroll where it is instead only works once it has
	// been drawn: fresh, xposition() reads 0 while the canvas sits at -5000,
	// and a position worked out from that lands outside the canvas.
	int left = child(0)->x() - x();
	int top = child(0)->y() - y();
	int right = left + child(0)->w();
	int bottom = top + child(0)->h();

	for (int n=1; n<children(); n++)
	{
		Fl_Widget *o = child(n);
		const int ox = o->x() - x();
		const int oy = o->y() - y();

		left = std::min(left, ox);
		top = std::min(top, oy);
		right = std::max(right, ox + o->w());
		bottom = std::max(bottom, oy + o->h());
	}

	// The page is what the scroll shows once its scrollbars are taken off.
	const int PageW = scroll->w() - scroll->scrollbar.w();
	const int PageH = scroll->h() - scroll->hscrollbar.h();

	// Where the middle of the patch has to sit for the view to be looking at
	// it. A patch larger than the page scrolls to its middle like any other:
	// anchoring the corner instead leaves the view on whichever devices
	// happen to be furthest up and left, which on a big patch is nowhere
	// near the work.
	int TargetX = (left + right) / 2 - PageW / 2;
	int TargetY = (top + bottom) / 2 - PageH / 2;

	// There is nothing to see past the edges of the canvas, and a view parked
	// outside it leaves the scrollbars describing somewhere the view is not:
	// the display stops tracking the scroll, and it stays that way into the
	// next patch because nothing else ever moves the view.
	TargetX = std::max(0, std::min(TargetX, w() - PageW));
	TargetY = std::max(0, std::min(TargetY, h() - PageH));

	// Where the canvas itself has to end up for that offset to be at the top
	// left of the view.
	const int DesiredX = scroll->x() - TargetX;
	const int DesiredY = scroll->y() - TargetY;

	// scroll_to displaces the children by (position - argument), so ask for
	// the argument that produces the displacement this needs. Going through
	// the displacement rather than handing it the offset directly is what
	// makes this work before the first draw, when the scroll's idea of its
	// own position is still 0 and the canvas is already at -5000; the next
	// draw re-derives the position from where the canvas actually is.
	scroll->scroll_to(scroll->xposition() + x() - DesiredX,
	                  scroll->yposition() + y() - DesiredY);
}


////////////////////////////////////////////////////////////////////////

void Fl_Canvas::Rename(Fl_DeviceGUI* Device)
{
	if (cb_Rename) cb_Rename(this,Device);
}

////////////////////////////////////////////////////////////////////////

Fl_DeviceGUI *Fl_Canvas::FindDevice(int ID)
{
	for(int n=0; n<children(); n++)
	{
		if(((Fl_DeviceGUI*)child(n))->GetID()==ID)
		{
			return (Fl_DeviceGUI*)child(n);
		}
	}
	return NULL;
}

/////////////////////////////////////////////////////////////////////////

void Fl_Canvas::ToTop(Fl_DeviceGUI *o)
{
	if (children()<2) return; //no need to do anything

	// cast away the const :P
	Fl_Widget** a=(Fl_Widget**)array();
	int p=find(o);

	if (p<0)
	{
		cerr<<"ToTop couldn't find widget!"<<endl;
		return;
	}

	Fl_Widget *temp=a[0];
	Fl_Widget *last=a[0];

	for(int n=1; n<children(); n++)
	{
		if (n>p) // after the widget in the list
		{
			// move the widgets up
			a[n-1]=a[n];
		}
	}

	a[children()-1]=o; // put the raised one at the top of the list
}

void Fl_Canvas::ToBot(Fl_DeviceGUI *o)
{
	if (children()<2) return; //no need to do anything

	// cast away the const :P
	Fl_Widget** a=(Fl_Widget**)array();
	int p=find(o);

	if (p<0)
	{
		cerr<<"ToBot couldn't find widget!"<<endl;
		return;
	}

	Fl_Widget *temp=a[0];
	Fl_Widget *last=a[0];

	for(int n=1; n<children(); n++)
	{
		if (n<=p) // before the widget in the list
		{
			// move the widgets down
			temp=a[n];
			a[n]=last;
			last=temp;
		}
	}

	a[0]=o; // put the lowered one at the top of the list
}

/////////////////////////////////////////////////////////////////////////

void Fl_Canvas::StreamWiresIn(istream &s, bool merge, bool paste)
{
	const size_t before = m_WireVec.size();
	int NumWires;

	if (!(s >> NumWires))
		return;

	// my bad, didn't version this stream - remove one day...
	if (paste || NumWires==-1)
	{
		int version;

		if (!paste)
		{
			if (!(s >> version >> NumWires))
				return;
		}

		for(int n=0; n<NumWires; n++)
		{
			CanvasWire NewWire;
			int dummy;

			s>>NewWire.OutputID;
			s>>dummy;
			s>>NewWire.OutputPort;
			s>>NewWire.OutputTerminal;
			s>>NewWire.InputID;
			s>>dummy;
			s>>NewWire.InputPort;
			s>>NewWire.InputTerminal;
			if (!s)
				return;

			if (paste || merge)
			{
				std::map<int, int>::iterator inputID = MapNewDeviceIds.find( NewWire.InputID);
				std::map<int, int>::iterator outputID = MapNewDeviceIds.find(NewWire.OutputID);

				if ((inputID != MapNewDeviceIds.end()) && (outputID != MapNewDeviceIds.end()))
				{
					NewWire.InputID = inputID->second;
					NewWire.OutputID = outputID->second;
				}
			}
			// A missing end, or a port the stand-in does not have, must not
			// drop the rest of the wires.
			Fl_DeviceGUI *source = FindDevice(NewWire.OutputID);
			Fl_DeviceGUI *destination = FindDevice(NewWire.InputID);
			if (!source || !destination
				|| NewWire.OutputPort < 0 || NewWire.OutputPort >= source->GetInfo()->NumOutputs
				|| NewWire.InputPort < 0 || NewWire.InputPort >= destination->GetInfo()->NumInputs)
			{
				std::cerr << "SSM: Skipping unavailable wire "
					<< NewWire.OutputID << ":" << NewWire.OutputPort << " -> "
					<< NewWire.InputID << ":" << NewWire.InputPort << ".\n";
			}
			else if (source->AddConnection(NewWire.OutputPort + source->GetInfo()->NumInputs) &&
				destination->AddConnection(NewWire.InputPort))
			{
				m_WireVec.push_back(NewWire);
					// Notify connection by callback
				cb_Connection(this,(void*)&NewWire);
				m_Graph.AddConnection(NewWire.OutputID,NewWire.OutputTerminal,NewWire.InputID,NewWire.InputTerminal);
			}
		}
	}
	else
	{
		for(int n=0; n<NumWires; n++)
		{
			CanvasWire NewWire;
			int dummy;

			s>>NewWire.OutputID;
			s>>dummy;
			s>>NewWire.OutputPort;
			s>>NewWire.InputID;
			s>>dummy;
			s>>NewWire.InputPort;
			if (!s)
				return;

			if (paste || merge)
			{
				std::map<int, int>::iterator inputID = MapNewDeviceIds.find( NewWire.InputID);
				std::map<int, int>::iterator outputID = MapNewDeviceIds.find(NewWire.OutputID);

				if ((inputID != MapNewDeviceIds.end()) && (outputID != MapNewDeviceIds.end()))
				{
					NewWire.InputID = inputID->second;
					NewWire.OutputID = outputID->second;
				}
			}

			Fl_DeviceGUI *source = FindDevice(NewWire.OutputID);
			Fl_DeviceGUI *destination = FindDevice(NewWire.InputID);
			if (!source || !destination
				|| NewWire.OutputPort < 0 || NewWire.OutputPort >= source->GetInfo()->NumOutputs
				|| NewWire.InputPort < 0 || NewWire.InputPort >= destination->GetInfo()->NumInputs)
			{
				std::cerr << "SSM: Skipping unavailable wire "
					<< NewWire.OutputID << ":" << NewWire.OutputPort << " -> "
					<< NewWire.InputID << ":" << NewWire.InputPort << ".\n";
			}
			else if (source->AddConnection(NewWire.OutputPort + source->GetInfo()->NumInputs) &&
				destination->AddConnection(NewWire.InputPort))
			{
				m_WireVec.push_back(NewWire);

				// Notify connection by callback
				cb_Connection(this,(void*)&NewWire);
				m_Graph.AddConnection(NewWire.OutputID,false,NewWire.InputID,false);
			}
		}
	}

	if (!paste && !merge && (NumWires < 0 || m_WireVec.size() - before != (size_t)NumWires))
		s.setstate(std::ios::failbit);
}


void Fl_Canvas::cb_DeleteDeviceGroup (Fl_Widget* widget, void* data) {
     ((Fl_Canvas *)data)->cb_DeleteDeviceGroup_i();
}

inline void Fl_Canvas::cb_DeleteDeviceGroup_i() {
       DeleteSelection ();
}

void Fl_Canvas::cb_AddDeviceFromMenu (Fl_Widget* widget, void* data) {
     ((Fl_Canvas *)widget->parent())->cb_AddDeviceFromMenu_i (widget, data);
}

inline void Fl_Canvas::cb_AddDeviceFromMenu_i (Fl_Widget* widget, void* data) {
       if (cb_AddDevice) {
          int args[3];
          args[0]=*(int*)data;
          args[1]=m_x;
          args[2]=m_y;
          cb_AddDevice (this, args);
       }
}

////////////////////////////////////////////////////////////////////////

istream &operator>>(istream &s, Fl_Canvas &o)
{
	o.ReadWires(s, false, false);
	return s;
}

Spiral::Core::Description &Describe(Spiral::Core::Description &d, Fl_Canvas &o)
{
	int version=0;
	d.Value(-1).Separator(" ").Value(version).Separator(" ");

	d.Value(o.m_WireVec.size()).Line();

	for(vector<CanvasWire>::iterator i=o.m_WireVec.begin();
		i!=o.m_WireVec.end(); i++)
	{
		d.Value(i->OutputID).Separator(" ");
		d.Value(0).Separator(" ");
		d.Value(i->OutputPort).Separator(" ");
		d.Value(i->OutputTerminal).Separator(" ");
		d.Value(i->InputID).Separator(" ");
		d.Value(0).Separator(" ");
		d.Value(i->InputPort).Separator(" ");
		d.Value(i->InputTerminal).Line();
	}

	return d;
}

ostream &operator<<(ostream &s, Fl_Canvas &o)
{
	Spiral::Core::Description d;
	Describe(d, o);
	d.Write(s);
	return s;
}
