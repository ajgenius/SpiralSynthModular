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
#include "../ClassicTPTMode.h"

#ifndef FormantFilterPLUGIN
#define FormantFilterPLUGIN

class FormantFilterPlugin : public Spiral::Core::Device
{
public:
 	FormantFilterPlugin();
	virtual ~FormantFilterPlugin();
	
	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();

	
	void Randomise();
	void Clear();
	float GetVowel() { return AsFloat(m_Vowel); }
	unsigned GetMode() { return AsUnsigned(Mode); }

private:
	void ExecuteLegacy();
	void ExecuteTPT();

	class VowelProperty : public Spiral::Core::BoundedFloatProperty
	{
	public:
		VowelProperty() : BoundedFloatProperty(0, 4, 0.0001f, 0.001f), m_LastAccepted(0), m_Channels(NULL) {}
		float Read();
		virtual void RegisterChannel(Spiral::Core::ChannelHandler &channels, std::string label);

	private:
		virtual void Store(float value);
		float m_LastAccepted;
		Spiral::Core::ChannelHandler *m_Channels;
	};

	VowelProperty m_Vowel;
	Spiral::Core::ClassicTPTMode Mode;
	bool m_TPTActive;
		
	double memory[5][10];
	double m_ic[3][2];
	
	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, FormantFilterPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, FormantFilterPlugin &o);
};
Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, FormantFilterPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, FormantFilterPlugin &o);

#endif
