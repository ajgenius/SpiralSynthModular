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
#include "Device.h"
#include "JoystickInput.h"
#include "ThreadCompatibility.h"

class JoystickPlugin : public Spiral::Core::Device, public Spiral::Core::JoystickInput
{
public:
	JoystickPlugin();
	void SetController(const State &state) override {
		SSMCompat::Lock lock(m_Mutex);
		m_Controller=state;
	}

	void Execute();
	void Describe(Spiral::Core::Description &) {}
	void Apply(Spiral::Core::Description::Reader &) {}

private:
	SSMCompat::Mutex m_Mutex;
	State m_Controller, m_Current;
	float m_Last[3];
};
