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

#include "EventList.h"
#include <string>

using namespace std;

namespace Spiral
{
namespace Core
{

ListedEvent::ListedEvent() :
ID(-1),
Group(0),
Type(NO_TYPE),
Channel(0),
Start(0.0f),
Length(0.0f),
LastState(false),
AtStart(false),
AtEnd(false)
{
}

bool ListedEvent::UpdateState(float Time)
{
	AtStart=false;
	AtEnd=false;

	bool State=(Time>Start && Time<Start+Length);

	if (State && !LastState)
		AtStart = true;
	if (!State && LastState)
		AtEnd = true;

	LastState=State;

	return State;
}

/////////////////////////////////////////////////////////

EventList::EventList() :
Type(ARRANGE_MAP),
Zoom(1.0f),
GridSizeX(0),
GridSizeY(10),
PixelsPerSec(100),
StartLoop(1.0f),
EndLoop(2.0f),
Pos(0),
LastPos(0),
BarLength(1),
BeatsBar(4),
TimeOffset(0.0f),
NextID(0),
Revision(0)
{
}

vector<EventInfo> EventList::GetEvents(float Time)
{
	Pos = (int)((Time-TimeOffset)*PixelsPerSec);

	vector<EventInfo> EventVec;
	for (map<int,ListedEvent>::iterator i=Events.begin(); i!=Events.end(); i++)
	{
		ListedEvent &Event = i->second;

		bool State=Event.UpdateState(Time);

		EventInfo::Type type=EventInfo::ON;

		if (Event.AtStart)
			type = EventInfo::START;
		if (Event.AtEnd)
			type = EventInfo::END;

		// Collect the events happening now, or just finished
		if (State || Event.AtEnd)
		{
			EventVec.push_back(EventInfo(Event.ID,Event.Group,type,Event.Start));
		}
	}
	return EventVec;
}

int EventList::AddEvent(int x, int Group, int w, int EventType)
{
	if (GridSizeX)
		x -= x % GridSizeX;

	ListedEvent Event;
	Event.ID=NextID++;
	Event.Group=Group;
	Event.Type=EventType;
	Event.Start=x/(float)PixelsPerSec;
	Event.Length=w/(float)PixelsPerSec;
	Events[Event.ID]=Event;
	Revision++;

	return Event.ID;
}

int EventList::AddEventTime(float Start, int Group, float Length, int EventType)
{
	return AddEvent((int)(Start*(float)PixelsPerSec), Group, (int)(Length*(float)PixelsPerSec), EventType);
}

void EventList::SetEventLength(int ID, float Length)
{
	map<int,ListedEvent>::iterator i=Events.find(ID);
	if (i == Events.end())
		return;

	i->second.Length=Length;
	Revision++;
}

void EventList::MoveEvent(int ID, float Start, int Group, float Length)
{
	map<int,ListedEvent>::iterator i=Events.find(ID);
	if (i == Events.end())
		return;

	i->second.Start=Start;
	i->second.Group=Group;
	i->second.Length=Length;
}

void EventList::RemoveEvent(int ID)
{
	if (Events.erase(ID))
		Revision++;
}

void EventList::RemoveAllEvents()
{
	Events.clear();
	NextID=0;
	Revision++;
}

void EventList::SetZoomLevel(float s)
{
	Zoom=s;
	PixelsPerSec=int(100/Zoom);
}

/////////////////////////////////////////////////////

istream &operator>>(istream &s, EventList &o)
{
	string dummy;
	s>>dummy;
	if (dummy != "EventMap")
		cerr << "Error in stream before EventMap" << endl;
	int type = o.Type;

	if (s >> type)
		o.Type = type;
	s>>o.Zoom;
	s>>o.GridSizeX;
	s>>o.GridSizeY;
	s>>o.PixelsPerSec;
	s>>o.StartLoop;
	s>>o.EndLoop;
	s>>o.Pos;
	s>>o.LastPos;
	s>>o.BarLength;
	s>>o.BeatsBar;

	int Num;

	s>>Num;
	float st,lt;
	int g,t;

	for (int n=0; n<Num; n++)
	{
		s>>st>>g>>lt>>t;
		o.AddEventTime(st,g,lt,t);
	}

	return s;
}

ostream &operator<<(ostream &s, const EventList &o)
{
	s<<"EventMap ";
	s<<o.Type<<" ";
	s<<o.Zoom<<" ";
	s<<o.GridSizeX<<" ";
	s<<o.GridSizeY<<" ";
	s<<o.PixelsPerSec<<" ";
	s<<o.StartLoop<<" ";
	s<<o.EndLoop<<" ";
	s<<o.Pos<<" ";
	s<<o.LastPos<<" ";
	s<<o.BarLength<<" ";
	s<<o.BeatsBar<<" ";

	s<<o.Events.size()<<" ";

	for (map<int,ListedEvent>::const_iterator i=o.Events.begin(); i!=o.Events.end(); i++)
	{
		s<<i->second.Start<<" "<<i->second.Group<<" "<<
		i->second.Length<<" "<<i->second.Type<<" ";
	}
	s<<endl;

	return s;
}

}
}
