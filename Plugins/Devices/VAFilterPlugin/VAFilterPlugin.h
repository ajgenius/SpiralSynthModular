/*  SpiralSound
 *  Copyright (C) 2026 A. Johnson
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "Device.h"
#include "VAFilterCore.h"
#include "../RetainedIndexProperty.h"

#ifndef VAFILTERPLUGIN
#define VAFILTERPLUGIN

class VAFilterPlugin : public Spiral::Core::Device
{
public:
	VAFilterPlugin();
	virtual ~VAFilterPlugin();

	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void Execute();
	virtual void Reset();

	unsigned GetType() { return AsUnsigned(Type); }
	unsigned GetSlope() { return AsUnsigned(Slope); }
	float GetCutoff() { return AsFloat(Cutoff); }
	float GetResonance() { return AsFloat(Resonance); }
	float GetGain() { return AsFloat(Gain); }
	float GetDrive() { return AsFloat(Drive); }

private:
	void ClearState();

	Spiral::Core::RetainedIndexProperty Type;
	Spiral::Core::RetainedIndexProperty Slope;
	Spiral::Core::FloatProperty Cutoff;
	Spiral::Core::FloatProperty Resonance;
	Spiral::Core::FloatProperty Gain;
	Spiral::Core::FloatProperty Drive;

	unsigned m_UsedType, m_UsedSlope;
	float m_LastCutoff, m_LastQ, m_LastGain, m_LastDrive;
	VAFilter::State m_State;

	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, VAFilterPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, VAFilterPlugin &o);
};
Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, VAFilterPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, VAFilterPlugin &o);

#endif
