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

#ifndef OscillatorPLUGIN
#define OscillatorPLUGIN

#include "../RandomVoiceDevice.h"

class OscillatorPlugin : public Spiral::RandomVoiceDevice<OscillatorPlugin>, public LiveAudioFormat
{
public:
	explicit OscillatorPlugin(Spiral::VoiceRandom *random = NULL);
	virtual ~OscillatorPlugin();

	virtual PluginInfo &Initialise(const HostInfo *Host);
	virtual void 		Execute();
	virtual void		Reset();
	virtual void ChangeAudioFormat()
	{
		ResetPorts();
	}

	virtual void	    Describe(Spiral::Core::Description &d);
	virtual void	    Apply(Spiral::Core::Description::Reader &r);
	virtual void	    Migrate(Spiral::Core::Description &d);

	typedef char Type;
	enum {NONE,SQUARE,SAW,NOISE};
	enum {OCTAVE_ORIGIN=3};

	void ModulateFreq(Sample *data) {m_FreqModBuf=data;}
	void ModulatePulseWidth(Sample *data) {m_PulseWidthModBuf=data;}
	void ModulateSHLen(Sample *data) {m_SHModBuf=data;}

	void NoteTrigger(int V,int s,int v);
	int GetOctave()
	{
		return AsSigned(m_Octave);
	}

	int OctaveShift()
	{
		return AsSigned(m_Octave) - OCTAVE_ORIGIN;
	}

	float GetFineFreq()
	{
		return AsFloat(m_FineFreq);
	}

	float GetPulseWidth()
	{
		return AsFloat(m_PulseWidth);
	}

	Type GetType()
	{
		return (Type)AsUnsigned(m_Type);
	}

	float GetSHLen()
	{
		return AsFloat(m_SHLen);
	}

	float GetModAmount()
	{
		return AsFloat(m_ModAmount);
	}

private:

	// Voice specific parameter
	int   m_Note;
	int   m_CyclePos;
	float m_LastFreq;

        // Common voice parameters
	Spiral::Core::SetProperty m_Type;
	Spiral::Core::SignedProperty m_Octave;
	Spiral::Core::FloatProperty m_FineFreq;
	Spiral::Core::FloatProperty m_PulseWidth;
	Spiral::Core::FloatProperty m_SHLen;
	Spiral::Core::FloatProperty m_ModAmount;
	short  m_Noisev;

	Sample *m_FreqModBuf;
	Sample *m_PulseWidthModBuf;
	Sample *m_SHModBuf;

	static const int FIXED;

	friend Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, OscillatorPlugin &o);
	friend Spiral::Core::Description &Describe(Spiral::Core::Description &d, OscillatorPlugin &o);
};

Spiral::Core::Description::Reader &Apply(Spiral::Core::Description::Reader &r, OscillatorPlugin &o);
Spiral::Core::Description &Describe(Spiral::Core::Description &d, OscillatorPlugin &o);

#endif
