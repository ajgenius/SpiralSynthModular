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

#include "Device.h"
#include <FL/Fl_Pixmap.H>

#ifndef SmoothPLUGIN
#define SmoothPLUGIN

class SmoothPlugin : public Spiral::Core::Device
{
public:
 	SmoothPlugin();
	virtual ~SmoothPlugin();
	
	virtual PluginInfo& Initialise(const HostInfo *Host);
	virtual SpiralGUIType*  CreateGUI();
	virtual void 		Execute();
	virtual void		Reset();
	virtual void	    StreamOut(std::ostream &s);
	virtual void	    StreamIn(std::istream &s);
	
	float GetUp()
	{
		return AsFloat(m_Up);
	}

	float GetDown()
	{
		return AsFloat(m_Down);
	}

private:

	Spiral::Core::FloatProperty m_Up;
	Spiral::Core::FloatProperty m_Down;
	float m_Value;
};

#endif
