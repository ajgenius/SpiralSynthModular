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

#ifndef MasherPLUGIN
#define MasherPLUGIN

#include "../RandomVoiceDevice.h"

static const int MAX_GRAINSTORE_SIZE = 1000;

class MasherPlugin : public Spiral::RandomVoiceDevice<MasherPlugin>
{
public:
	explicit MasherPlugin(Spiral::VoiceRandom *random = NULL);
	virtual ~MasherPlugin();
	
	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();
	
	// has to be defined in the plugin	
		
	float GetGrainPitch()
	{
		return AsFloat(m_GrainPitch);
	}

	int GetGrainStoreSize()
	{
		return AsSigned(m_GrainStoreSize);
	}

	int GetDensity()
	{
		return AsSigned(m_Density);
	}

	int GetRandomness()
	{
		return AsSigned(m_Randomness);
	}
	
	void Randomise();

private:
	Spiral::Core::SignedProperty m_GrainStoreSize;
	Spiral::Core::SignedProperty m_Density;
	Spiral::Core::SignedProperty m_Randomness;
	Spiral::Core::FloatProperty m_GrainPitch;
	
	unsigned m_ReadGrain;
	unsigned m_WriteGrain;
	
	Sample m_GrainStore[MAX_GRAINSTORE_SIZE];
	
	struct GrainDesc
	{
		int Pos;
		int Grain;
	};
	
	std::vector<GrainDesc> m_OverlapVec;
	
	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, MasherPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, MasherPlugin &o);
};
Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, MasherPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, MasherPlugin &o);

#endif
