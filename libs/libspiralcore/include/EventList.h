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

#ifndef SPIRAL_CORE_EVENT_LIST_H
#define SPIRAL_CORE_EVENT_LIST_H

#include <iostream>
#include <map>
#include <vector>

namespace Spiral
{
	namespace Core
	{
		struct ListedEvent
		{
			enum Type {NO_TYPE, MELODY, PERCUSSION};

			ListedEvent();
			bool UpdateState(float Time);

			int   ID;
			int   Group;
			int   Type;
			int   Channel;
			float Start;
			float Length;
			bool  LastState;
			bool  AtStart;
			bool  AtEnd;
		};

		class EventInfo
		{
		public:
			enum Type{START,ON,END};
			EventInfo(int ID, int Group, Type t, float s)
	{
		m_ID = ID;
		m_Group = Group;
		m_Type = t;
		m_SectionStart = s;
	}
			int m_ID;
			int m_Group;
			Type m_Type;
			float m_SectionStart;
		};

		class EventList
		{
		public:
			enum ModeType {ARRANGE_MAP, MELODY_MAP, PERCUSSION_MAP};

			EventList();

			std::vector<EventInfo> GetEvents(float Time);

			int   AddEvent(int x, int Group, int w, int Type);
			int   AddEventTime(float Start, int Group, float Length, int Type);
			void  SetEventLength(int ID, float Length);
			void  MoveEvent(int ID, float Start, int Group, float Length);
			void  RemoveEvent(int ID);
			void  RemoveAllEvents();
			void  SetZoomLevel(float s);

			int   Type;
			float Zoom;
			int   GridSizeX;
			int   GridSizeY;
			int   PixelsPerSec;
			float StartLoop;
			float EndLoop;
			int   Pos;
			int   LastPos;
			float BarLength;
			int   BeatsBar;
			float TimeOffset;
			int   NextID;
			std::map<int, ListedEvent> Events;
			unsigned Revision;
		};

		std::istream &operator>>(std::istream &s, EventList &o);
		std::ostream &operator<<(std::ostream &s, const EventList &o);
	}
}

#endif
