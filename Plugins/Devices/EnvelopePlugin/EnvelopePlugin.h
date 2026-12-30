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

#ifndef EnvelopePLUGIN
#define EnvelopePLUGIN

static const int NUM_CHANNELS = 4;
static const int FIRST_CV_PORT = 2;
static const int NUM_CV_PORTS = 6;

class EnvelopePlugin : public Spiral::Core::Device, public LiveAudioFormat
{
public:
 	EnvelopePlugin();
	virtual ~EnvelopePlugin();
	
	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();
	virtual void ChangeAudioFormat();

		
	float GetAttack()
	{
		return AsFloat(m_Attack);
	}

	float GetDecay()
	{
		return AsFloat(m_Decay);
	}

	float GetSustain()
	{
		return AsFloat(m_Sustain);
	}

	float GetRelease()
	{
		return AsFloat(m_Release);
	}

	float GetVolume()
	{
		return AsFloat(m_Volume);
	}

	float GetTrigThresh()
	{
		return AsFloat(m_TrigThresh);
	}
		
private:
	// Voice specific parameters
	bool   m_Trigger;
	float  m_t;
	
	// Common voice parameters
	Spiral::Core::FloatProperty m_Attack;
	Spiral::Core::FloatProperty m_Decay;
	Spiral::Core::FloatProperty m_Sustain;
	Spiral::Core::FloatProperty m_Release;
	Spiral::Core::FloatProperty m_Volume;
	Spiral::Core::FloatProperty m_TrigThresh;
	Spiral::Core::ToggleProperty m_CVPorts[NUM_CV_PORTS];
	float m_SampleTime;
	
	float m_Current;
	
	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, EnvelopePlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, EnvelopePlugin &o);
};
Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, EnvelopePlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, EnvelopePlugin &o);

#endif
