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
#pragma once
namespace Spiral
{
namespace Core
{
class JoystickInput
{
public:
	static const int DeviceID = 112;
	struct State {
		float axis[3]={0,0,0};
		bool invert[3]={false,false,false};
		unsigned buttons=0;
		float Value(int i) const
		{
			return invert[i] ? -axis[i] : axis[i];
		}
	};

	virtual ~JoystickInput() = default;
	virtual void SetController(const State &state) = 0;
};
}
}
