/*  DeviceGUI composite Widget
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

#include <config.h>
#include "Fl_DeviceGUI.h"
#include "DeviceClassRegistry.h"
#include "Fl_Canvas.h"
#include "Fl_Canvas.h"
#include "PawfalInput.h"
#include "SpiralInfo.h"
#include <algorithm>
#include <FL/Fl_RGB_Image.H>
#ifdef HAVE_FLTK_PNG
#include <FL/Fl_PNG_Image.H>
#endif
#ifdef HAVE_FLTK_SVG
#include <FL/Fl_SVG_Image.H>
#endif
#include <sstream>
#include <map>
#include <zlib.h>

namespace {
#include "../Art/CollapsedIcons.inc"

const int iconSize = 44;
const int iconBytes = iconSize * iconSize * 4;
const size_t iconCount = sizeof(iconIDs) / sizeof(iconIDs[0]);

struct DeviceImages {
	typedef std::map<int, Fl_Image *> Cache;
	typedef std::map<string, Fl_Image *> Named;
	Cache images;
	Named named;
	unsigned char pixels[iconCount * iconBytes];
	bool ready;

	DeviceImages() {
		z_stream z = z_stream();
		ready = inflateInit2(&z, 16 + MAX_WBITS) == Z_OK;
		if (!ready)
			return;

		z.next_in = const_cast<Bytef *>(iconData);
		z.avail_in = sizeof(iconData);
		z.next_out = pixels;
		z.avail_out = sizeof(pixels);
		ready = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == sizeof(pixels);
		inflateEnd(&z);
	}

	~DeviceImages()
	{
		for (Cache::iterator i = images.begin(); i != images.end(); ++i)
			delete i->second;
		for (Named::iterator i = named.begin(); i != named.end(); ++i)
			delete i->second;
	}

private:
	DeviceImages(const DeviceImages &);
	DeviceImages &operator=(const DeviceImages &);
};

DeviceImages &Images()
{
	static DeviceImages images;

	return images;
}
}

Fl_Image *Fl_DeviceGUI::IconFile(const string &name, int size)
{
	const Spiral::Core::DeviceClassRegistry *devices = Spiral::Core::DeviceClassRegistry::Get();

#ifdef HAVE_FLTK_SVG
	const string svg = devices->FindIcon(name, "scalable", ".svg");
	if (!svg.empty())
	{
		Fl_SVG_Image *image = new Fl_SVG_Image(svg.c_str());
		if (!image->fail())
		{
			image->resize(size, size);
			return image;
		}

		delete image;
	}
#endif

#ifdef HAVE_FLTK_PNG
	ostringstream folder;
	folder << size << "x" << size;
	const string png = devices->FindIcon(name, folder.str(), ".png");
	if (!png.empty())
	{
		Fl_PNG_Image *image = new Fl_PNG_Image(png.c_str());
		if (image->w() > 0)
			return image;

		delete image;
	}
#endif

	return NULL;
}

Fl_Image *Fl_DeviceGUI::CollapsedIcon(const Spiral::Core::DeviceClass &device)
{
	DeviceImages &sheet = Images();
	Fl_Image *&image = sheet.images[device.ID];
	if (!image)
		image = IconFile(device.IconName, iconSize);

	if (!image && device.Icon)
	{
		const int *id = std::find(iconIDs, iconIDs + iconCount, device.ID);
		if (sheet.ready && id != iconIDs + iconCount)
			image = new Fl_RGB_Image(sheet.pixels + (id - iconIDs) * iconBytes,
				iconSize, iconSize, 4);
		else
			image = new Fl_Pixmap(device.Icon);
	}

	return image;
}

Fl_Image *Fl_DeviceGUI::CollapsedIcon(const string &name)
{
	if (name.empty())
		return NULL;

	DeviceImages::Named &named = Images().named;
	DeviceImages::Named::iterator found = named.find(name);

	if (found == named.end())
		found = named.insert(std::make_pair(name, IconFile(name, iconSize))).first;

	return found->second;
}

int Fl_DeviceGUI::Numbers[1024];

Fl_PortButton::Fl_PortButton(int x, int y, int w, int h, const char *n) :
Fl_Button(x,y,w,h,n)
{
	m_ConnectionCount=0;
}

int Fl_PortButton::handle(int event)
{
	if (event==FL_PUSH)
	{
		m_LastButton=Fl::event_button();

		if (m_LastButton == 1)
		{
			if (m_Type==INPUT && value()) return 1;
			do_callback();
			return 1;
		}

		if (m_LastButton == 3)
		{
			do_callback();
			return 1;
		}
	}

	return 1;
}

Fl_DeviceGUI::Fl_DeviceGUI(const DeviceGUIInfo& Info, SpiralGUIType *PW, Fl_Image *Icon, bool Terminal) :
Fl_Group (Info.XPos, Info.YPos, Info.Width+(PortGroupWidth*2), Info.Height+TitleBarHeight, ""),
m_PluginWindow (NULL),
m_Icon (Icon),
m_Name (Info.Name),
m_ID (-1),
m_DelMe (false),
m_IsTerminal (Terminal),
m_Minimised (true)
{
	for (int n = 0; n < 1024; n++)
		Numbers[n] = n;

	type(1);
	box((Fl_Boxtype)SpiralInfo::GUIDEVICE_Box);
    labeltype(FL_ENGRAVED_LABEL);
    align(FL_ALIGN_TOP_LEFT|FL_ALIGN_INSIDE);
	color(SpiralInfo::GUICOL_Device);

	m_MiniWidth=w();
	m_MiniHeight=h();

	m_DragBar = new Fl_DragBar(Info.XPos, Info.YPos, Info.Width+PortGroupWidth*2, TitleBarHeight, m_Name.c_str());
	m_DragBar->copy_label(m_Name.c_str());
	m_DragBar->labelsize(10);
	m_DragBar->type(Fl_DragBar::FLDRAG);
	m_DragBar->color(SpiralInfo::GUICOL_Device);

	m_Menu = new Fl_Menu_Button(x(),y(),w(),h(),"");
	m_Menu->type(Fl_Menu_Button::POPUP3);
	m_Menu->textsize(8);

	m_Menu->add("rename", 0, (Fl_Callback*)cb_Rename,this);
	m_Menu->add("delete", 0, (Fl_Callback*)cb_Delete,this);
	m_Menu->hide();

	m_IconButton = NULL;
	if (Icon)
	{
		m_IconButton = new Fl_Button(x(), y(), Icon->w(), Icon->h());
		m_IconButton->box(FL_NO_BOX);
		m_IconButton->image(Icon);
	}

	m_Alert = new Fl_Button(x()+w()-9, y(), 8, TitleBarHeight, "!");
	m_Alert->labelfont(FL_HELVETICA_BOLD);
	m_Alert->labelsize(12);
	m_Alert->labelcolor(FL_RED);
	m_Alert->box(FL_NO_BOX);
	m_Alert->down_box(FL_NO_BOX);
	m_Alert->tooltip("The sound broke here and was muted. Click to clear it.");
	m_Alert->callback(cb_Alert, this);
	m_Alert->hide();

	m_PluginWindow = PW;
	if (m_PluginWindow) {
           m_PluginWindow->hide();
           add (m_PluginWindow);
           m_PluginWindow->SetResizeCallback (&cb_Resize, this);
	}
	resizable(NULL);
	//Add the input/output ports
	Setup(Info, true);
}

void Fl_DeviceGUI::Clear()
{
	if (Fl::focus() && contains(Fl::focus()))
		Fl::focus(NULL);

	end();
}

inline void Fl_DeviceGUI::cb_Resize_i (void) {
     if (m_PluginWindow && m_PluginWindow->visible() && !m_DelMe && !m_Minimised)
     {
        const int left = x(), top = y();
        int viewLeft, viewTop;
        ViewCorner (viewLeft, viewTop);
        ResizeToPluginWindow();
        position (left < viewLeft ? x() : left, top < viewTop ? y() : top);
     }
}

void Fl_DeviceGUI::cb_Resize (Fl_DeviceGUI *o) {
     o->cb_Resize_i();
}


int Fl_DeviceGUI::handle (int event) {
    Fl_Canvas *canvas = dynamic_cast<Fl_Canvas*>(parent());
    const bool menu = canvas && event == FL_PUSH && Fl::event_button() == FL_RIGHT_MOUSE;

    if (menu && ((m_DragBar && Fl::event_inside(m_DragBar)) ||
                 (m_IconButton && m_IconButton->visible() && Fl::event_inside(m_IconButton))))
    {
       canvas->DeviceMenu(this);
       return 1;
    }

    if (event == FL_PUSH && canvas && m_PluginWindow && m_PluginWindow->visible()
        && Fl::event_inside(m_PluginWindow) && canvas->HaveSelection())
    {
       const vector<int> selected = canvas->Selection().m_DeviceIds;
       if (std::find(selected.begin(), selected.end(), GetID()) != selected.end())
       {
          if (menu)
          {
             canvas->DeviceMenu(this);
             return 1;
          }
          Fl_Widget *drag = m_DragBar;
          Fl::pushed(drag);

          return drag->handle(event);
       }
    }

    int t=Fl_Group::handle(event);
    if (menu && !t)
    {
       canvas->DeviceMenu(this);
       return 1;
    }

    if (event == FL_PUSH && !t && Fl::event_button() == FL_LEFT_MOUSE && m_Minimised && m_PluginWindow
        && !m_IconButton && !(m_DragBar && Fl::event_inside(m_DragBar)))
    {
       Maximise();
       return 1;
    }

    // IF we are starting a drag in select mode, don't change state
    if (event == FL_PUSH && Fl::event_button() && ((Fl_Canvas*)parent())->HaveSelection())
    {
       const vector<int> selected = ((Fl_Canvas*)parent())->Selection().m_DeviceIds;
       if (std::find(selected.begin(), selected.end(), GetID()) != selected.end())
       {
          Fl_Widget *drag = m_DragBar;
          Fl::pushed(drag);

          return drag->handle(event);
	}
       
       return 1;
    }

    // Click on icon in minimised device - Maximise, hide icon
    if (m_IconButton && m_IconButton->value()) {
       m_IconButton->value (false);
       if (m_PluginWindow && !m_DelMe) {
          if (!m_PluginWindow->visible()) Maximise();
       }
    }
    // plugin GUI killed - minimise device, show icon.
    // else-if: Maximise() in this same event must not immediately Minimise()
    // if show() has not yet marked the child visible.
    else if (!m_Minimised && m_PluginWindow && !m_PluginWindow->visible()) {
       Minimise();
       if (m_IconButton) m_IconButton->show();
    }

    return 1;
}

void Fl_DeviceGUI::draw () {
     if (!(damage() & ~FL_DAMAGE_CHILD))
		 clear_damage(FL_DAMAGE_ALL);

	int left = 0, right = 0;

	for (int i = 0; !m_Minimised && m_PluginWindow && i < m_PluginWindow->children(); ++i)
	{
		const Fl_Widget *button = m_PluginWindow->child(i);

		if (!button->visible() || !dynamic_cast<const Fl_Button *>(button) || button->y() >= m_DragBar->y() + m_DragBar->h())
			continue;

		if (button->x() < x() + w() / 2)
			left = std::max(left, button->x() + button->w() - x());
		else
			right = std::max(right, x() + w() - button->x());
	}

	m_DragBar->Margins(left, right);
     Fl_Group::draw ();
}

void Fl_DeviceGUI::ViewCorner (int &left, int &top) const {
     left = top = 0;

     for (const Fl_Group *group = parent(); group && group->type() < FL_WINDOW; group = group->parent()) {
         left = std::max (left, group->x());
         top = std::max (top, group->y());
     }
}

void Fl_DeviceGUI::ResizeToPluginWindow (void) {
     if (!m_PluginWindow) return;
     if (m_PluginWindow->h()+2 > m_MiniHeight)
        Resize (m_PluginWindow->w()+(PortGroupWidth*2)-5, m_PluginWindow->h()+2);
     else
        Resize (m_PluginWindow->w()+(PortGroupWidth*2)-5, m_MiniHeight);
}

void Fl_DeviceGUI::Minimise() {
     m_Minimised = true;
     Resize (m_MiniWidth, m_MiniHeight);
}

void Fl_DeviceGUI::Maximise() {
     if (!m_PluginWindow) return;
     m_Minimised=false;
     m_PluginWindow->show();
     if (m_IconButton) m_IconButton->hide();
     ResizeToPluginWindow();
     if (parent()) ((Fl_Canvas*)parent())->ToTop(this);
}

void Fl_DeviceGUI::Resize (int width, int height) {
     int oldw = w();
     int oldh = h();
     size (width, height);
     m_DragBar->size (width, m_DragBar->h());
     for (int n=m_Info.NumInputs; n<(int)m_PortVec.size(); n++)
         m_PortVec[n]->position (x()+width-8, m_PortVec[n]->y());
     position (x()+(oldw-w())/2, y()+(oldh-h())/2);
     m_Menu->resize (x(), y(), width, height);
     m_Alert->position (x()+width-9, m_Alert->y());
     PositionIcon();
     if (parent()) parent()->redraw();
}

void Fl_DeviceGUI::OfferIcon(const string &name)
{
	if (!m_IconButton || name == m_IconName)
		return;

	Fl_Image *icon = CollapsedIcon(name);

	m_IconName = name;
	m_IconButton->image(icon ? icon : m_Icon);
	m_IconButton->size(m_IconButton->image()->w(), m_IconButton->image()->h());
	PositionIcon();
	redraw();
}

void Fl_DeviceGUI::cb_Alert (Fl_Widget *o, void *v)
{
	Fl_DeviceGUI *device = (Fl_DeviceGUI *)v;
	device->SetAlert(false);
	if (device->parent())
		((Fl_Canvas *)device->parent())->ClearDevice(device);
}

void Fl_DeviceGUI::SetAlert (bool on)
{
	if (on == (m_Alert->visible() != 0))
		return;

	if (on)
		m_Alert->show();
	else
		m_Alert->hide();
	redraw();
}

void Fl_DeviceGUI::PositionIcon()
{
    if (!m_IconButton)
		return;

    m_IconButton->position(x() + (w() - m_IconButton->w()) / 2,
                           y() + (h() - m_IconButton->h()) / 2 + 2);
}

unsigned Fl_DeviceGUI::OutputsWired() const
{
	unsigned wired = 0;

	for (size_t n = m_Info.NumInputs; n < m_PortVec.size() && n < (size_t)m_Info.NumInputs + 32; ++n)
		if (m_PortVec[n]->GetCount() > 0)
			wired |= 1u << (n - m_Info.NumInputs);

	return wired;
}

void Fl_DeviceGUI::Setup(const DeviceGUIInfo& Info, bool FirstTime)
{
	SetupPorts(Info, FirstTime, false);
}

void Fl_DeviceGUI::SetupPorts(const DeviceGUIInfo &Info, bool FirstTime, bool preserveConnections,
	const vector<int> *movedInputs, const vector<int> *movedOutputs, bool reconnect)
{
	// Disconnect removed ports while the old buttons and DSP inputs still exist.
	if (parent() && !FirstTime)
	{
		if (preserveConnections)
		{
			if (movedInputs)
				((Fl_Canvas*)parent())->MovePorts(this, true, *movedInputs);
			if (movedOutputs)
				((Fl_Canvas*)parent())->MovePorts(this, false, *movedOutputs);
			if (reconnect)
				((Fl_Canvas*)parent())->Reconnect(this);
			((Fl_Canvas*)parent())->PruneConnections(this, Info.NumInputs, Info.NumOutputs);
		}
		else
			((Fl_Canvas*)parent())->ClearConnections(this);
	}
	m_Info=Info;

	// delete the current ports
	for(vector<Fl_PortButton*>::iterator i=m_PortVec.begin();
			i!=m_PortVec.end(); i++)
	{
		remove(*i);
		delete(*i);
	}

	m_PortVec.clear();

	int InputX=x()+2;
	int OutputX=0;
	int StartY=y()+TitleBarHeight;
	int PortNum=0;

	if (FirstTime || (preserveConnections && !reconnect))
		m_MiniHeight=m_Info.Height+TitleBarHeight;
	bool Maximised = (m_PluginWindow && m_PluginWindow->visible());
	if (!Maximised)
	{
		h(m_MiniHeight);
		PositionIcon();
		OutputX=x()+PortGroupWidth+m_Info.Width+4;
	}
	else
	{
		OutputX=x()+w()-8;
	}

	for (int n=0; n<m_Info.NumInputs; n++)
	{
		Fl_PortButton* NewInput = new Fl_PortButton(InputX,StartY+PortDist*n,PortSize,PortSize,"");
		NewInput->type(1);
		NewInput->SetType(Fl_PortButton::INPUT);
		NewInput->value(false);
		NewInput->box(FL_ROUNDED_BOX);

        Fl_Color col = (Fl_Color) WIRE_COL0;
         int ptype = (n >= 0 && n < (int)m_Info.PortTypes.size()) ? m_Info.PortTypes[n] : 0;
         switch (ptype) {
             case 0:     col = (Fl_Color) WIRE_COL0;
                         break;
             case 1:     col = (Fl_Color) WIRE_COL1;
                         break;
             case 2:     col = (Fl_Color) WIRE_COL2;
                         break;
             case 3:     col = (Fl_Color) WIRE_COL3;
                         break;
             case 4:     col = (Fl_Color) WIRE_COL4;
                         break;
             default:    col = (Fl_Color) WIRE_COL0;
         }
 		NewInput->selection_color(col);

		NewInput->down_box(FL_ROUNDED_BOX);
		if (n >= 0 && n < (int)m_Info.PortTips.size())
			NewInput->tooltip(m_Info.PortTips[n].c_str());
		NewInput->callback((Fl_Callback*)cb_Port,(void*)&Numbers[PortNum]);
		m_PortVec.push_back(NewInput);
		add(NewInput);
		PortNum++;
	}

	for (int n=0; n<m_Info.NumOutputs; n++)
	{
		Fl_PortButton* NewOutput = new Fl_PortButton(OutputX,StartY+PortDist*n,PortSize,PortSize,"");
		NewOutput->type(1);
		NewOutput->SetType(Fl_PortButton::OUTPUT);
		NewOutput->value(false);
		NewOutput->box(FL_ROUNDED_BOX);

        Fl_Color col = (Fl_Color) WIRE_COL0;
         int out_idx = n + m_Info.NumInputs;
         int ptype = (out_idx >= 0 && out_idx < (int)m_Info.PortTypes.size()) ? m_Info.PortTypes[out_idx] : 0;
         switch (ptype) {
             case 0:     col = (Fl_Color) WIRE_COL0;
                         break;
             case 1:     col = (Fl_Color) WIRE_COL1;
                         break;
             case 2:     col = (Fl_Color) WIRE_COL2;
                         break;
             case 3:     col = (Fl_Color) WIRE_COL3;
                         break;
             case 4:     col = (Fl_Color) WIRE_COL4;
                         break;
             default:    col = (Fl_Color) WIRE_COL0;
         }
 		NewOutput->selection_color(col);

		NewOutput->down_box(FL_ROUNDED_BOX);
		if (out_idx >= 0 && out_idx < (int)m_Info.PortTips.size())
			NewOutput->tooltip(m_Info.PortTips[out_idx].c_str());
		NewOutput->callback((Fl_Callback*)cb_Port,(void*)&Numbers[PortNum]);
		m_PortVec.push_back(NewOutput);
		add(NewOutput);
		PortNum++;
	}
	if (parent() && !FirstTime && preserveConnections)
		((Fl_Canvas*)parent())->RestorePortConnections(this);
}

bool Fl_DeviceGUI::AddConnection(int n)
{
	if ( n < (int)m_PortVec.size() )
	{
		m_PortVec[n]->Add();
		m_PortVec[n]->value(1);
		redraw();
		return true;
	}
	return false;
}

void Fl_DeviceGUI::RemoveConnection(int n)
{
	m_PortVec[n]->Remove();
	if (!m_PortVec[n]->GetCount())
	{
		m_PortVec[n]->value(0);
		redraw();
	}
}

void Fl_DeviceGUI::OfferInput(int n, bool offered)
{
	if (n < 0 || n >= m_Info.NumInputs || n >= (int)m_PortVec.size())
		return;

	const bool shown = offered || m_PortVec[n]->GetCount() > 0;

	if (shown == PortShown(n))
		return;

	if (shown)
		m_PortVec[n]->show();
	else
		m_PortVec[n]->hide();

	for (int i = 0, row = 0; i < m_Info.NumInputs && i < (int)m_PortVec.size(); ++i)
		if (PortShown(i))
			m_PortVec[i]->position(m_PortVec[i]->x(), y() + TitleBarHeight + PortDist * row++);

	if (parent())
		parent()->redraw();
	else
		redraw();
}

void Fl_DeviceGUI::FitSockets()
{
	int shown = 0;
	for (int n = 0; n < m_Info.NumInputs && n < (int)m_PortVec.size(); ++n)
		shown += PortShown(n);

	const int height = TitleBarHeight +
		(shown < m_Info.NumInputs ? HeightFor(std::max(shown, m_Info.NumOutputs)) : m_Info.Height);

	if (height == m_MiniHeight)
		return;

	const int left = x(), top = y();
	m_MiniHeight = height;
	if (m_Minimised)
		Resize(m_MiniWidth, m_MiniHeight);
	else
		ResizeToPluginWindow();
	position(left, top);
}

inline void Fl_DeviceGUI::cb_Port_i(Fl_Button* o, void* v)
{
	int Port=*(int*)(v);
	Fl_PortButton *PortButton = (Fl_PortButton *)o;
	PortType Pt;

	if (m_DelMe) return;

	// Find out if this is an input or an output.
	if (Port<m_Info.NumInputs)
	{
		Pt=INPUT;
	}
	else
	{
		Pt=OUTPUT;
		Port-=m_Info.NumInputs;
	}

	if (PortButton->GetLastButton()==1)
	{
		((Fl_Canvas*)(parent()))->PortClicked(this,Pt,Port,1);
	}
	else
	{
		((Fl_Canvas*)(parent()))->PortClicked(this,Pt,Port,0);
	}

}
void Fl_DeviceGUI::cb_Port(Fl_Button* o, void* v)
{((Fl_DeviceGUI*)(o->parent()))->cb_Port_i(o,v);}

inline void Fl_DeviceGUI::cb_Rename_i(Fl_Menu_Button* o, void* v)
{
	char name[256];
	if (Pawfal_Input("Rename the module:",m_DragBar->label(),name) && ShownName() != name)
	{
		SetName(name);
		((Fl_Canvas*)(parent()))->Rename(this);
	}
}
void Fl_DeviceGUI::cb_Rename(Fl_Menu_Button* o, void* v)
{((Fl_DeviceGUI*)(o->parent()))->cb_Rename_i(o,v);}

void Fl_DeviceGUI::ShowName()
{
	const string shown = ShownName();

	if (shown != m_DragBar->label())
		m_DragBar->copy_label(shown.c_str());
}

void Fl_DeviceGUI::Rename()
{
	cb_Rename_i(m_Menu, NULL);
}

inline void Fl_DeviceGUI::cb_Delete_i(Fl_Menu_Button* o, void* v)
{
	m_DelMe=true;
}
void Fl_DeviceGUI::cb_Delete(Fl_Menu_Button* o, void* v)
{((Fl_DeviceGUI*)(o->parent()))->cb_Delete_i(o,v);}
