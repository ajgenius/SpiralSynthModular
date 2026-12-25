/*  SpiralSound
 *  Copyleft (C) 2002 David Griffiths <dave@pawfal.org>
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

#include <config.h>
#include <stdio.h>
#include <iostream>
#include "EditorClassRegistry.h"

using namespace std;
using namespace Spiral::Core;

EditorClassRegistry *EditorClassRegistry::m_Singleton = NULL;

EditorClassRegistry::EditorClassRegistry()
{
}

EditorClassRegistry::~EditorClassRegistry()
{
	for (vector<EditorClass*>::iterator i=m_PluginVec.begin();
	     i!=m_PluginVec.end(); i++)
	{
		delete *i;
	}
	m_PluginVec.clear();
}

EditorClassRegistry *EditorClassRegistry::Get()
{
	if (!m_Singleton)
	{
		m_Singleton = new EditorClassRegistry;
		PluginManager::Get()->RegisterKind(m_Singleton);
	}
	return m_Singleton;
}

void EditorClassRegistry::PackUpAndGoHome()
{
	if (!m_Singleton) return;
	// Releases every module of this kind first.
	PluginManager::Get()->UnregisterKind(m_Singleton);
	delete m_Singleton;
	m_Singleton = NULL;
}

unsigned EditorClassRegistry::LoadModules(const SearchPaths &roots)
{
	return PluginManager::Get()->Load(*this, roots);
}

const char *EditorClassRegistry::HostABI() const
{
	return SSM_HOST_ABI;
}

bool EditorClassRegistry::Accept(void *entry, const string &path)
{
	const EditorDescriptor *module = ((GetEditorFn)entry)();

	if (!module || module->ForDevice < 0 || !module->Create)
	{
		cerr << "Incomplete plugin module: " << path << endl;
		return false;
	}

	EditorClass editor;
	editor.ForDevice = module->ForDevice;
	editor.Toolkit = "fltk";
	editor.Create = module->Create;
	editor.Module = path;

	// A second editor for this device is not an error; it is just not kept.
	return Register(editor);
}

void EditorClassRegistry::Release(void *, const string &path)
{
	for (vector<EditorClass*>::iterator i=m_PluginVec.begin();
	     i!=m_PluginVec.end();)
	{
		if ((*i)->Module == path)
		{
			delete *i;
			i = m_PluginVec.erase(i);
		}
		else i++;
	}
}

bool EditorClassRegistry::Register(const EditorClass &editor)
{
	if (editor.ForDevice < 0 || Find(editor.ForDevice, editor.Toolkit)) return false;
	m_PluginVec.push_back(new EditorClass(editor));
	return true;
}

const EditorClass *EditorClassRegistry::Find(int ForDevice, const string &Toolkit) const
{
	for (vector<EditorClass*>::const_iterator i=m_PluginVec.begin();
	     i!=m_PluginVec.end(); i++)
	{
		if ((*i)->ForDevice==ForDevice && (*i)->Toolkit==Toolkit)
			return *i;
	}
	return NULL;
}
