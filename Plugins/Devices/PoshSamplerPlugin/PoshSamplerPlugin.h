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

#ifndef PoshSamplerPLUGIN
#define PoshSamplerPLUGIN

#include "AsyncSampleLoader.h"
#include "Device.h"
#include "VoicePool.h"

static const int NUM_SAMPLES = 8;
static const int TRANSBUF_SIZE = 0x10000;

struct SampleDesc {
       float Velocity, Pitch;
       bool TriggerUp;
       bool Backwards;
       int SampleRate;
       bool Stereo;
};

class PoshSamplerPlugin : public Spiral::Core::Device, public VoiceOutputSource, public FirstVoiceInput {
   public:
      PoshSamplerPlugin();
      virtual ~PoshSamplerPlugin();
      virtual PluginInfo &Initialise (const HostInfo *Host);
      virtual void Execute();
      virtual void Reset();
      virtual void ExecuteCommands();
	virtual Sample *VoiceOutput(unsigned port, unsigned voice);

	virtual void Describe(Spiral::Core::Description &d);
      virtual void Apply(Spiral::Core::Description::Reader &r);
      virtual void Migrate(Spiral::Core::Description &d);
      virtual bool SaveExternalFiles (const std::string &Dir);
      virtual void LoadExternalFiles (const std::string &Dir, int withID=-1);
      enum GUICommands {NONE, LOAD, SAVE, SETPLAYPOINTS, SETREC, CUT, COPY, PASTE, CROP, MIX,
		REV, AMP, SETCURRENT, GETSAMPLE, DRAW};
      struct GUIArgs {
         int Num;
         bool Boole;
         long Start, End, LoopStart;
         char Name[256];
      };
	// waits for the file, so not while there's audio running
	bool LoadSample (int n, const std::string &Name);
	Spiral::Core::UnsignedProperty m_CurrentSample;
	Spiral::Core::ToggleProperty m_RecordingProp;
      void SaveSample (int n, const std::string &Name);
      Sample* GetSample (int n) { return m_SampleVec[n]; }
      float GetVolume(int n)
	  {
		  return SampleFloat(n, SLOT_VOLUME);
	  }

      float GetPitch(int n)
	  {
		  return SampleFloat(n, SLOT_PITCHMOD);
	  }

      bool GetReTrig(int n)
	  {
		  return SampleBool(n, SLOT_RETRIG);
	  }

      bool GetLoop(int n)
	  {
		  return SampleBool(n, SLOT_LOOP);
	  }

      bool GetPingPong(int n)
	  {
		  return SampleBool(n, SLOT_PINGPONG);
	  }

      int GetNote(int n)
	  {
		  return SampleSigned(n, SLOT_NOTE);
	  }

      int GetOctave(int n)
	  {
		  return SampleSigned(n, SLOT_OCTAVE) + 6;
	  }

      long GetPlayStart(int n)
	  {
		  return SampleSigned(n, SLOT_PLAYSTART);
	  }

      long GetLoopStart(int n)
	  {
		  return SampleSigned(n, SLOT_LOOPSTART);
	  }

      long GetLoopEnd(int n)
	  {
		  return SampleSigned(n, SLOT_LOOPEND);
	  }

      std::vector<Sample*> m_SampleVec;
      std::vector<SampleDesc*> m_SampleDescVec;

      enum SampleSlot
      {
         SLOT_VOLUME,
         SLOT_PITCHMOD,
         SLOT_LOOP,
         SLOT_PINGPONG,
         SLOT_NOTE,
         SLOT_OCTAVE,
         SLOT_SAMPLEPOS,
         SLOT_PLAYSTART,
         SLOT_LOOPSTART,
         SLOT_LOOPEND,
         SLOT_RETRIG,
         SLOT_COUNT
      };

      Spiral::Core::VectorProperty m_Samples;

      Spiral::Core::VectorProperty *NewSampleSettings (int Note);

      Spiral::Core::Property *Slot (int n, SampleSlot s)
      {
		  return (*static_cast<Spiral::Core::VectorProperty *>(m_Samples[n]))[s];
	  }

      Spiral::Core::FloatType &SampleFloat (int n, SampleSlot s)
      {
		  return ((Spiral::Core::FloatProperty *)Slot(n, s))->Value.AsFloat;
	  }

      Spiral::Core::SignedType &SampleSigned (int n, SampleSlot s)
      {
		  return ((Spiral::Core::SignedProperty *)Slot(n, s))->Value.AsSigned;
	  }

      bool &SampleBool (int n, SampleSlot s)
      {
		  return ((Spiral::Core::ToggleProperty *)Slot(n, s))->Value.AsBoolean;
	  }

	Spiral::Core::FloatProperty &SlotFloat (int n, SampleSlot s)
	{
		return *(Spiral::Core::FloatProperty *)Slot(n, s);
	}

	Spiral::Core::SignedProperty &SlotSigned (int n, SampleSlot s)
	{
		return *(Spiral::Core::SignedProperty *)Slot(n, s);
	}

	Spiral::Core::ToggleProperty &SlotBool (int n, SampleSlot s)
	{
		return *(Spiral::Core::ToggleProperty *)Slot(n, s);
	}

private:
	struct PlaybackRange;
	long TriggerStart(int slot, int frame);
	Spiral::Core::StringProperty m_SourceFiles[NUM_SAMPLES];
	char m_FileText[NUM_SAMPLES][4096];
	void SetSourceFile(int slot, const std::string &path);
	unsigned m_NamedSamples;
	bool m_OlderSave;
	void RestoreSample(int slot, const std::string &file);
	void InitializeSampleDescription (SampleDesc* NewDesc, int num, int Note);
	bool ClampRange (int n, long &s, long &e) const;
	void LengthChanged (int n, long previous);
	bool CanLoad(int slot, const std::string &path) const;
	bool TakeSample(int slot);
	void Cut (int n, long s, long e);
	void Copy (int n, long s, long e);
	void Paste (int n, long s, long e);
	void Mix (int n, long s, long e);
	void Crop (int n, long s, long e);
	void Reverse (int n, long s, long e);
	void Amp (int n, long s, long e);
	void Draw (int n, const char *stroke);
	int m_Current;
	GUIArgs m_GUIArgs;
	Sample m_CopyBuffer;
	int m_RecordSlot;
	bool m_FirstBlock;
	char m_SampleBuffer[TRANSBUF_SIZE];
	long m_SampleSize;
	Spiral::Core::SampleLoad m_Loads[NUM_SAMPLES];
	int m_Loaded;
	float m_InitialPitch[NUM_SAMPLES];
};

#endif
