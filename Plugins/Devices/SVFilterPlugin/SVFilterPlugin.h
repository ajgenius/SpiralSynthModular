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

#ifndef SVFILTERPLUGIN
#define SVFILTERPLUGIN

static const int NUM_CHANNELS = 4;

// A State Variable Filter
class SVFilterPlugin : public Spiral::Core::Device
{
public:
 	SVFilterPlugin();
	virtual ~SVFilterPlugin();
	
	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();
	
	virtual void Migrate(Spiral::Core::Description &d);
	
	float GetCutoff()    { return AsFloat(Cutoff); }
	float GetResonance() { return AsFloat(Resonance); } 
	unsigned GetMode()   { return AsUnsigned(Mode); }
	
	void Randomise();
	void Clear();

private:
	void ExecuteLegacy();
	void ExecuteTPT();

	Spiral::Core::UnitFloatProperty Cutoff, Resonance;
	Spiral::Core::ClassicTPTMode Mode;
	bool m_TPTActive;
	float m_LastCutoff, m_LastResonance;
	
	double fs; // Sample Rate
	double fc; // Cutoff
	double q;  // Resonance
	
	// Calculation
	double m_f, m_q, m_qnrm;
	 
	// Chamberlin outputs
	double m_h, m_b, m_l, m_p, m_n;

	// TPT integrator states
	double m_ic1, m_ic2;
		
	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, SVFilterPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, SVFilterPlugin &o);
};
Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, SVFilterPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, SVFilterPlugin &o);

#endif
