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

#ifndef MIXER_PLUGIN_H
#define MIXER_PLUGIN_H

#include "Device.h"

static const int MAX_CHANNELS = 16;

class MixerPlugin : public Spiral::Core::Device, public StablePortLayout {
  public:
      MixerPlugin();
      virtual ~MixerPlugin();
      virtual PluginInfo &Initialise(const HostInfo *Host);
      virtual void Execute();
      virtual void ExecuteCommands();
      virtual void Describe(Spiral::Core::Description &d);
      virtual void Apply(Spiral::Core::Description::Reader &r);
      // has to be defined in the plugin
      enum GUICommands { NONE, SETMIX, ADDCHAN, REMOVECHAN };
      struct GUIArgs {
	     int Num;
	     float Value;
             bool inPeak[MAX_CHANNELS];
             bool Peak;
      };
      float GetChannel(int n)
	  {
		  return ((Spiral::Core::FloatProperty *)m_ChannelVal[n])->Value.AsFloat;
	  }

	Spiral::Core::FloatProperty &Channel(int n)
	{
		return *(Spiral::Core::FloatProperty *)m_ChannelVal[n];
	}

	void SetChannel(int n, float s)
	  {
		  ((Spiral::Core::FloatProperty *)m_ChannelVal[n])->Value.AsFloat = s;
	  }

      int GetChannels (void) { return m_NumChannels; }
  private:
      void AddChannel (void);
      void RemoveChannel (void);
      void AddInputTip (int Channel);
      GUIArgs m_GUIArgs;
      int m_NumChannels;
      void SetChannels (int num);
	Spiral::Core::VectorProperty m_ChannelVal;
	Spiral::Core::UnsignedProperty m_Channels;
};

#endif
