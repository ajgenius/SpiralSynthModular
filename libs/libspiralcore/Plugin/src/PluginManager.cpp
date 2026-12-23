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
#include <cstring>
#include <iostream>
#include <algorithm>
#include "PluginManager.h"
#include "Folder.h"
#include "System.h"

using namespace std;
using namespace Spiral::Core;
using Spumoni::Path;
using Spumoni::System;

PluginManager *PluginManager::m_Singleton = NULL;

PluginManager::PluginManager()
{
}

PluginManager::~PluginManager()
{
	UnloadAll();
}

void PluginManager::PackUpAndGoHome()
{
	if (m_Singleton && !m_Singleton->UnloadAll())
		return;

	delete m_Singleton;
	m_Singleton = NULL;
}

bool PluginManager::UnregisterKind(PluginKind *kind)
{
	if (!kind || !kind->CanUnload())
		return false;

	for (size_t n = m_Modules.size(); n > 0; --n)
	{
		if (m_Modules[n - 1].Kind != kind)
			continue;

		ReleaseModule(m_Modules[n - 1]);
		m_Modules.erase(m_Modules.begin() + n - 1);
	}

	m_Kinds.erase(remove(m_Kinds.begin(), m_Kinds.end(), kind), m_Kinds.end());
	return true;
}

void PluginManager::RegisterKind(PluginKind *kind)
{
	if (!kind) return;
	for (vector<PluginKind*>::iterator i=m_Kinds.begin(); i!=m_Kinds.end(); i++)
		if (*i == kind) return;

	m_Kinds.push_back(kind);
}

static bool HasSuffix(const string &name, const char *suffix)
{
	const string ending = string(suffix) + PLUGIN_MODULE_EXT;
	return name.size() > ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0;
}

bool PluginKind::Claims(const string &file) const
{
	return HasSuffix(file, Suffix());
}

unsigned PluginManager::Load(PluginKind &kind, const SearchPaths &roots)
{
	unsigned loaded = 0;
	for (vector<string>::const_iterator i=roots.Paths().begin(); i!=roots.Paths().end(); i++)
		loaded += LoadRoot(kind, *i);

	return loaded;
}

unsigned PluginManager::LoadRoot(PluginKind &kind, const string &root)
{
	const string directory = root + "/" + kind.Subdirectory();

	// By name, so the same modules load in the same order everywhere.
	unsigned loaded = 0;
	vector<string> names;
	Path::List(directory, names);

	for (size_t n = 0; n < names.size(); ++n)
	{
		const string path = directory + "/" + names[n];

		if (Path::IsDirectory(path))
		{
			vector<string> modules;
			Path::List(path, modules);

			for (size_t m = 0; m < modules.size(); ++m)
				if (kind.Claims(modules[m]) && LoadModule(kind, path + "/" + modules[m]))
					++loaded;
		}
		else if (kind.Claims(names[n]) && LoadModule(kind, path))
			++loaded;
	}

	return loaded;
}

unsigned PluginManager::LoadAll(const SearchPaths &roots)
{
	unsigned loaded = 0;
	for (vector<PluginKind*>::iterator i=m_Kinds.begin(); i!=m_Kinds.end(); i++)
		loaded += Load(**i, roots);

	return loaded;
}

bool PluginManager::LoadModule(PluginKind &kind, const string &path)
{
	string error;
	void *handle = System::OpenLibrary(path, error);
	if (handle == NULL)
	{
		cerr << kind.Name() << " plugin " << path << ": " << error << endl;
		return false;
	}

	if (kind.HostABI())
	{
		typedef const char *(*TextFn)();
		TextFn GetHostABI = (TextFn)System::FindSymbol(handle, "SpiralPlugin_GetHostABI");
		const char *abi = GetHostABI ? GetHostABI() : NULL;

		if (!abi || strcmp(abi, kind.HostABI()) != 0)
		{
			cerr << "Incompatible " << kind.Name() << " module " << path << " (module ABI "
			     << (abi ? abi : "unspecified") << ", host ABI " << kind.HostABI()
			     << "). Rebuild the module for this host." << endl;
			System::CloseLibrary(handle);
			return false;
		}
	}

	void *entry = System::FindSymbol(handle, kind.EntrySymbol());
	if (!entry)
	{
		cerr << kind.Name() << " plugin " << path << ": no " << kind.EntrySymbol() << endl;
		System::CloseLibrary(handle);
		return false;
	}

	// The kind decides; it says why on its own.
	if (!kind.Accept(entry, path))
	{
		System::CloseLibrary(handle);
		return false;
	}

	Module module = { &kind, handle, entry, path };
	m_Modules.push_back(module);
	return true;
}

void PluginManager::ReleaseModule(const Module &module)
{
	module.Kind->Release(module.Entry, module.Path);
	System::CloseLibrary(module.Handle);
}

bool PluginManager::UnloadAll()
{
	// Check the whole set before releasing any descriptor or library.
	for (size_t n = 0; n < m_Modules.size(); ++n)
		if (!m_Modules[n].Kind->CanUnload())
			return false;

	for (size_t n = m_Modules.size(); n > 0; --n)
		ReleaseModule(m_Modules[n - 1]);

	m_Modules.clear();
	return true;
}
