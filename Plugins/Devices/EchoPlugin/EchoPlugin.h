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

#ifndef ECHOPLUGIN
#define ECHOPLUGIN

class EchoPlugin : public Spiral::Core::Device
{
    public:
 	EchoPlugin();
	virtual ~EchoPlugin();
	virtual PluginInfo &Initialise (const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();

	virtual void Describe(Spiral::Core::Description &d);
	virtual void Apply(Spiral::Core::Description::Reader &r);
	virtual void Migrate(Spiral::Core::Description &d);
	float GetDelay()
	{
		return AsFloat(m_Delay);
	}

	float GetFeedback()
	{
		return AsFloat(m_Feedback);
	}

        bool GetBounce()
		{
			return AsBoolean(m_Bounce);
		}
	//void Randomise();
    private:
	Spiral::Core::FloatProperty m_Delay;
	Spiral::Core::FloatProperty m_Feedback;
        Spiral::Core::ToggleProperty m_Bounce;
	int m_HeadPos, m_Buf0, m_Buf1;
	Sample m_Buffer[2];
	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, EchoPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, EchoPlugin &o);
};

Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, EchoPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, EchoPlugin &o);

#endif
