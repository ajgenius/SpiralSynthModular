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

#ifndef AnotherFilterPLUGIN
#define AnotherFilterPLUGIN

#include "../ClassicTPTMode.h"
#include "AnotherFilterTPT.h"

static const int NUM_CHANNELS = 4;

// A State Variable Filter
class AnotherFilterPlugin : public Spiral::Core::Device
{
public:
 	AnotherFilterPlugin();
	virtual ~AnotherFilterPlugin();
	
	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();

	
	float GetCutoff()    { return AsFloat(Cutoff); }
	float GetResonance() { return AsFloat(Resonance);  } 
	
	void Randomise();
private:
	// Shared Property Values
	Spiral::Core::RetainedFloatProperty Cutoff, Resonance;
	Spiral::Core::ClassicTPTMode Mode;
	bool m_TPTActive;
	AnotherFilterTPT::State m_TPT;

	void ClearFilter();
	void ExecuteClassic();
	void ExecuteTPT();
		
	// Calculation
	double w,q,r,c,vibrapos,vibraspeed;
	 	
	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, AnotherFilterPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, AnotherFilterPlugin &o);
};
Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, AnotherFilterPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, AnotherFilterPlugin &o);

#endif
