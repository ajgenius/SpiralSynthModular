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

#ifndef PLUGIN
#define PLUGIN

class NoisePlugin : public Spiral::Core::Device
{
public:
 	NoisePlugin();
	virtual ~NoisePlugin();

	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void 		Execute();
	virtual void	    Describe(Spiral::Core::Description &d);
	virtual void	    Apply(Spiral::Core::Description::Reader &r);
	virtual void	    Migrate(Spiral::Core::Description &d);

	enum Type {WHITE,PINK};
	Type GetType()
	{
		return (Type)AsUnsigned(m_Type);
	}
	
private:
	float b0,b1,b2,b3,b4,b5,b6;
	Spiral::Core::SetProperty m_Type;
};
#endif
