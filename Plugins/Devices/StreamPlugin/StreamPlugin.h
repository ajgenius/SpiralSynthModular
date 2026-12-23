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

#ifndef StreamPLUGIN
#define StreamPLUGIN

#include "Device.h"
#include "SampleStream.h"

class StreamPlugin : public Spiral::Core::Device {
   public:
      StreamPlugin();
      virtual ~StreamPlugin();
      virtual PluginInfo &Initialise (const HostInfo *Host);
      virtual void Execute();
      virtual void Reset();

      virtual void ExecuteCommands();
      virtual void Describe(Spiral::Core::Description &d);
      virtual void Apply(Spiral::Core::Description::Reader &r);
      enum GUICommands { NONE, SET_TIME, LOAD, RESTART, STOP, PLAY };
      // has to be defined in the plugin
      float GetVolume(void)
	  {
		  return AsFloat(m_Volume);
	  }

      float GetPitch(void)
	  {
		  return AsFloat(m_PitchMod);
	  }

   private:
      Spiral::Core::SampleStream m_File;
      Sample m_SampleL, m_SampleR;
      int m_SampleRate, m_SampleSize;
      bool m_ChunkHere;
      float m_SamplePos;
      Spiral::Core::SignedProperty m_StreamPos;
      Spiral::Core::FloatProperty m_GlobalPos, m_Pitch, m_Pos;
      enum Mode { PLAYM, STOPM } m_Mode;
      struct GUIArgs {
	     float  Time;
	     char FileName[256];
	} m_GUIArgs;
	Spiral::Core::FloatProperty m_TimeOut, m_MaxTime;
	Spiral::Core::ToggleProperty m_Playing;

      Spiral::Core::FloatProperty m_Volume, m_PitchMod;
	Spiral::Core::StringProperty m_FileName;
	float GetLength (void);
      // Commands
      void ReadChunk (int start);
      void SetTime (float seconds);
      void OpenStream (void);
      void StreamArrived (void);
};

#endif
