/*  JoystickPlugin
 *  Copyleft (C) 2002 William Bland <wjb@abstractnonsense.com>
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
#include "JoystickPlugin.h"
#include "SpiralIcon.xpm"
#include "config.h"

extern "C" {
const char *SpiralPlugin_GetHostVersion() { return PACKAGE_VERSION; }
const char *SpiralPlugin_GetHostABI() { return SSM_HOST_ABI; }
SpiralPlugin *SpiralPlugin_CreateInstance()
{
	return new JoystickPlugin;
}

int SpiralPlugin_GetType() { return SPIRAL_PLUGIN_TYPE_DEVICE; }
const char **SpiralPlugin_GetIcon() { return SpiralIcon_xpm; }
int SpiralPlugin_GetID() { return 112; }
std::string SpiralPlugin_GetName()
{
	return "Joystick";
}

std::string SpiralPlugin_GetGroupName()
{
	return "Control";
}
}

JoystickPlugin::JoystickPlugin()
{
	m_PluginInfo.Name="Joystick";
	m_PluginInfo.Width=356;
	m_PluginInfo.Height=314;
	m_PluginInfo.NumInputs=0;
	m_PluginInfo.NumOutputs=6;
	const char *tips[] = {
		"X-axis CV Out", "Y-axis CV Out", "Z-axis CV Out",
		"Button 1 trigger Out", "Button 2 trigger Out", "Button 3 trigger Out"
	};
	m_PluginInfo.PortTips.assign(tips, tips + 6);
	for (int i = 0; i < 3; ++i)
		m_Last[i] = 0;
}

void JoystickPlugin::Execute()
{
	{
		SSMCompat::TryLock lock(m_Mutex);
		if (lock.Acquired())
			m_Current = m_Controller;
	}

	const int size=m_HostInfo->BUFSIZE;
	for (int i = 0; i < 3; ++i)
	{
		const float target=m_Current.Value(i);
		const float step=(target-m_Last[i])/size;
		const float gate=(m_Current.buttons & (1u<<i)) ? 1.f : 0.f;

		for (int n = 0; n < size; ++n)
		{
			SetOutput(i,n,m_Last[i]+n*step);
			SetOutput(i+3,n,gate);
		}

		m_Last[i]=target;
	}
}
