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

#include <FL/Fl_Group.H>
#include <FL/Fl_Output.H>
#include <FL/Fl_Image.H>
#include <FL/Fl_Menu_Button.H>
#include <pthread.h>
#include <vector>
#include <string>
#include "GraphSort.h"
#include "Fl_DeviceGUI.h"
#include "Description.h"
#include "PatchDescription.h"

#ifndef CANVAS_WIDGET
#define CANVAS_WIDGET

using namespace std;

class Fl_DeviceGUI;

class CanvasWire
{
public:
	CanvasWire() { Clear(); }

	void Clear()
	{
		OutputPort=-1;
		OutputID=-1;
		OutputTerminal=false;
		InputPort=-1;
		InputID=-1;
		InputTerminal=false;
		DelMe=false;
	}

	int OutputID;
	int OutputPort;
	bool OutputTerminal;
	int InputID;
	int InputPort;
	bool InputTerminal;
	bool DelMe;
};

class CanvasGroup
{
public:
	CanvasGroup() { Clear(); }

	void Clear()
	{
		m_DeviceIds.clear();
	}

	vector<int> m_DeviceIds;
};

class Fl_Canvas : public Fl_Group
{
public:
	Fl_Canvas(int x, int y, int w, int h, const char *name);
	~Fl_Canvas();
	Fl_Menu_Button *m_Menu;

	virtual void draw();
	virtual int handle(int event);
	int globalhandle(int event);

	void PortClicked(Fl_DeviceGUI* Device, int Type, int Port, bool Value);
	void Rename(Fl_DeviceGUI* Device);

	void SetConnectionCallback(Fl_Callback* s) { cb_Connection=s; }
	void SetUnconnectCallback(Fl_Callback* s) { cb_Unconnect=s; }
	void SetAddDeviceCallback(Fl_Callback* s) { cb_AddDevice=s; }
	void SetRenameCallback(Fl_Callback* s) { cb_Rename=s; }
	void SetCutDeviceGroupCallback(Fl_Callback* s) { cb_CutDeviceGroup=s; }
	void SetCopyDeviceGroupCallback(Fl_Callback* s) { cb_CopyDeviceGroup=s; }
	void SetPasteDeviceGroupCallback(Fl_Callback* s) { cb_PasteDeviceGroup=s; }
	void SetMergePatchCallback (Fl_Callback* s) { cb_MergePatch=s; }
	void SetAboutPatchCallback (Fl_Callback* s) { cb_AboutPatch=s; }
	// The last item on the popup, after a divider: the patch's own entry
	// below the device groups. Added once the plugins are in, so it
	// lands at the end rather than ahead of them.
	void AddAboutPatch ();

        void DeleteSelection (void);
	void ClearConnections(Fl_DeviceGUI* Device);
	void PruneConnections(Fl_DeviceGUI* Device, int inputs, int outputs);
	void MoveInputs(Fl_DeviceGUI* Device, const vector<int> &to);
	void RestorePortConnections(Fl_DeviceGUI* Device);
	void RemoveDevice(Fl_DeviceGUI* Device);
	void Clear();
	// Scroll the view back to where a fresh window starts.
	void ResetView();
	// Scroll the view so the patch sits in the middle of it.
	void CenterPatch();
        void AddPluginName(const string &s, int ID);

        GraphSort* GetGraph() { return &m_Graph; }

	void Poll();

	void ToTop(Fl_DeviceGUI *o);
	void ToBot(Fl_DeviceGUI *o);

	void StreamSelectionWiresIn(istream &s, map<int,int> NewDeviceIds, bool merge, bool paste);
	void StreamSelectionWiresOut(ostream &s);

	void ReadWires(istream &s, bool merge, bool paste);

	void ClearLoadedOutputPorts()
	{
		m_LoadedOutputPorts.clear();
		m_LoadedAmps.clear();
	}

	void NoteLoadedAmp(int id, int port, int amp)
	{
		m_LoadedAmps[make_pair(id, port)] = amp;
	}

	void NoteLoadedOutputPorts(int fileID, const std::vector<long> &ports)
	{
		if (!ports.empty())
			m_LoadedOutputPorts[fileID] = ports;
	}

	static int LoadedOutputPort(int fileID, int port);

	static void AppendSelection(int DeviceId, Fl_Canvas *data)
	{
		Fl_DeviceGUI *o =  data->FindDevice(DeviceId);
		if (o)
		{
			data->m_HaveSelection = true;
			data->m_Selection.m_DeviceIds.push_back(DeviceId);
			o->SetOnDragCallback(Fl_Canvas::cb_OnDrag_s, data);
			data->redraw();
		}
	}


	static void ClearSelection(Fl_Canvas *data)
	{
		data->m_HaveSelection=false;
		data->m_Selection.Clear();
		data->redraw();
	}

	static void EnablePaste(Fl_Canvas *data) { data->m_CanPaste=true; }

	bool HaveSelection() {return m_HaveSelection; }
	bool CanPaste() {return m_CanPaste; }
	CanvasGroup Selection() { return m_Selection; }

	void SetGraphLock(pthread_mutex_t *lock)
	{
		m_GraphLock = lock;
	}

	static void SetDeviceCallbacks(Fl_DeviceGUI *device, Fl_Canvas *data)
	{
		device->SetOnDragCallback(Fl_Canvas::cb_OnDrag_s, data);
		device->SetOnClickCallback(Fl_Canvas::cb_OnDragClick_s, data);
	}

private:
	void PopupEditMenu (Fl_Group *group);
	void DrawSelection();
	void CalculateSelection();
	void DrawWires();
	void ClearIncompleteWire();
	void RemoveWire(vector<CanvasWire>::iterator i);
	void DrawIncompleteWire();
	bool UserMakingConnection();
	Fl_DeviceGUI *FindDevice(int ID);
	Fl_Image *m_BG;
	char *m_BGData;
	void (*cb_Connection)(Fl_Widget*, void*);
	void (*cb_Unconnect)(Fl_Widget*, void*);
	void (*cb_AddDevice)(Fl_Widget*, void*);
	void (*cb_Rename)(Fl_Widget*, void*);
	void (*cb_CutDeviceGroup)(Fl_Widget*, void*);
	void (*cb_CopyDeviceGroup)(Fl_Widget*, void*);
	void (*cb_PasteDeviceGroup)(Fl_Widget*, void*);
	void (*cb_MergePatch)(Fl_Widget*, void*);
	void (*cb_AboutPatch)(Fl_Widget*, void*);
        map<int,int> MapNewDeviceIds;
	bool HasBothPorts(const CanvasWire &wire);
	bool LaterWireTakes(const std::vector<CanvasWire> &wires, size_t n);
	void ConnectLoadedWire(CanvasWire wire, int &lost);
	std::map<pair<int, int>, int> m_LoadedAmps;
	static std::map<int, std::vector<long> > m_LoadedOutputPorts;
	vector<CanvasWire> m_WireVec;
	CanvasWire m_IncompleteWire;
	GraphSort m_Graph;
	pthread_mutex_t *m_GraphLock;
	void LockGraph();
	void UnlockGraph();
	CanvasGroup m_Selection;
	bool m_CanPaste, m_HaveSelection, m_Selecting;
	int m_x, m_y, m_UpdateTimer, m_DragX, m_DragY;
	int m_StartSelectX, m_StartSelectY, m_EndSelectX,m_EndSelectY;
	friend istream &operator>>(istream &s, Fl_Canvas &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, Fl_Canvas &o);
	friend void Describe(Spiral::Core::PatchDescription &patch, Fl_Canvas &o);
	friend void Apply(const Spiral::Core::PatchDescription &patch, Fl_Canvas &o, const std::map<std::string, int> &ids);
	// Callbacks
        static void cb_OnDrag_s (Fl_Widget* widget, int x, int y, void* data);
        inline void cb_OnDrag_i (Fl_Widget* widget, int x,int y);
        static void cb_OnDragClick_s (Fl_Widget* widget, int event, int button, int shift_state, void* data);
        inline void cb_OnDragClick_i(Fl_Widget* widget, int event, int button,int shift_state);
        static void cb_DeleteDeviceGroup (Fl_Widget* widget, void* data);
        inline void cb_DeleteDeviceGroup_i();
        static void cb_AddDeviceFromMenu (Fl_Widget* widget, void* data);
        inline void cb_AddDeviceFromMenu_i (Fl_Widget* widget, void* data);
};

istream &operator>>(istream &s, Fl_Canvas &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, Fl_Canvas &o);
void Describe(Spiral::Core::PatchDescription &patch, Fl_Canvas &o);
void Apply(const Spiral::Core::PatchDescription &patch, Fl_Canvas &o, const std::map<std::string, int> &ids);
ostream &operator<<(ostream &s, Fl_Canvas &o);

#endif
