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
#include <vector>

static const int MAX_CHANNELS = 16;

class MixerPlugin : public Spiral::Core::Device {
  public:
      MixerPlugin();
      virtual ~MixerPlugin();
      virtual PluginInfo &Initialise(const HostInfo *Host);
      virtual SpiralGUIType *CreateGUI();
      virtual void Execute();
      virtual void ExecuteCommands();
      virtual void StreamOut(std::ostream &s);
      virtual void StreamIn(std::istream &s);
      // has to be defined in the plugin
      virtual void UpdateGUI() { Fl::check(); }
      enum GUICommands { NONE, SETMIX, ADDCHAN, REMOVECHAN };
      struct GUIArgs {
	     int Num;
	     float Value;
             bool inPeak[MAX_CHANNELS];
      };
      float GetChannel (int n) { return m_Volume[n]->Value.AsFloat; }
      int GetChannels (void) { return AsUnsigned(m_NumChannels); }
  private:
      void AddChannel (void);
      void RemoveChannel (void);
      void AddInputTip (int Channel);
      void EnsureChannelProperties();
      GUIArgs m_GUIArgs;
      Spiral::Core::UnsignedProperty m_NumChannels;
      Spiral::Core::ToggleProperty m_Peak;
      void SetChannels (int num);
      std::vector<Spiral::Core::FloatProperty*> m_Volume;
      std::vector<Spiral::Core::ToggleProperty*> m_VolumePeak;
};

#endif
