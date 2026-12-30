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
#include "DeviceClassRegistry.h"
#include "ApplicationPaths.h"
#include "PanelRegistry.h"
#include "Gzip.h"
#include "PluginManifest.h"
#include "PassthroughPlugin.h"
#include "Folder.h"

using namespace std;
using namespace Spiral::Core;

DeviceClassRegistry *DeviceClassRegistry::m_Singleton = NULL;

DeviceClassRegistry::DeviceClassRegistry()
{
}

DeviceClassRegistry::~DeviceClassRegistry()
{
	for (vector<DeviceClass*>::iterator i=m_PluginVec.begin();
	     i!=m_PluginVec.end(); i++)
	{
		delete *i;
	}
	m_PluginVec.clear();
}

DeviceClassRegistry *DeviceClassRegistry::Get()
{
	if (!m_Singleton)
	{
		m_Singleton = new DeviceClassRegistry;
		PluginManager::Get()->RegisterKind(m_Singleton);
	}
	return m_Singleton;
}

void DeviceClassRegistry::PackUpAndGoHome()
{
	if (!m_Singleton) return;
	// Releases every module of this kind first.
	PluginManager::Get()->UnregisterKind(m_Singleton);
	delete m_Singleton;
	m_Singleton = NULL;
}

SpiralPlugin *DeviceClass::CreateInstance() const
{
	SpiralPlugin *plugin = Build ? Build(*this) : (Create ? Create() : NULL);

	if (plugin)
		plugin->Named(Name);

	return plugin;
}

BuiltinDevice::BuiltinDevice(ClassFunction function)
{
	List().push_back(function);
}

vector<BuiltinDevice::ClassFunction> &BuiltinDevice::List()
{
	static vector<ClassFunction> list;

	return list;
}

const vector<BuiltinDevice::ClassFunction> &BuiltinDevice::All()
{
	return List();
}

unsigned DeviceClassRegistry::RegisterBuiltins()
{
	unsigned count = 0;
	const vector<BuiltinDevice::ClassFunction> &builtins = BuiltinDevice::All();

	for (size_t i = 0; i < builtins.size(); ++i)
		if (Register(builtins[i]()))
			++count;

	return count;
}

bool DeviceClassRegistry::ReadManifest(const unsigned char *data, size_t size, DeviceClass &device, string &error)
{
	string text;

	if (!data || !Spumoni::Gzip::Decompress(data, size, text, error))
		return false;

	PluginManifest manifest;

	if (!manifest.Parse(text, error))
		return false;

	if (manifest.type != "dsp" && manifest.type != "audio-driver")
	{
		error = "not a dsp manifest";

		return false;
	}

	device.ID = manifest.id;
	device.Name = manifest.name;
	device.Category = manifest.category;
	device.Version = manifest.version;
	device.Authors = manifest.authors;
	device.Panel = manifest.ui;

	return true;
}

unsigned DeviceClassRegistry::LoadModules(const SearchPaths &roots)
{
	unsigned count = RegisterBuiltins();

	for (vector<string>::const_iterator root = roots.Paths().begin(); root != roots.Paths().end(); ++root)
	{
		count += LoadBuiltins(*root);
		count += PluginManager::Get()->Load(*this, *root);
	}

	return count;
}

unsigned DeviceClassRegistry::LoadBuiltins(const string &root)
{
	string base = root;
	if (!base.empty() && base[base.size() - 1] != '/')
		base += '/';
	base += Subdirectory();
	vector<string> names;
	Spumoni::Path::List(base, names);

	unsigned count = 0;
	for (size_t i = 0; i < names.size(); ++i)
	{
		const string manifest = base + "/" + names[i] + "/info.json";
		if (!Spumoni::Path::IsFile(manifest))
			continue;
		DeviceClass device;

		if (PassthroughPlugin::ReadClass(manifest, device) && Register(device))
			++count;
	}

	return count;
}

const char *DeviceClassRegistry::HostABI() const
{
	return SSM_HOST_ABI;
}

bool DeviceClassRegistry::Accept(void *entry, const string &path)
{
	const DeviceDescriptor *module = ((GetDeviceFn)entry)();

	if (!module || !module->Manifest || !module->Create)
	{
		cerr << "Incomplete plugin module: " << path << endl;
		return false;
	}

	DeviceClass device;
	size_t size = 0;
	const unsigned char *manifest = module->Manifest(&size);
	string error;

	if (!ReadManifest(manifest, size, device, error))
	{
		cerr << "Invalid embedded manifest in " << path << ": " << error << endl;
		return false;
	}

	device.Icon = module->Icon;
	device.Create = module->Create;
	device.Module = path;

	const string file = path.substr(path.rfind('/') + 1);
	device.IconName = file.substr(0, file.rfind(Suffix()));

	// A second module with this ID is not an error; it is just not kept.
	return Register(device);
}

void DeviceClassRegistry::Release(void *, const string &path)
{
	for (vector<DeviceClass*>::iterator i=m_PluginVec.begin();
	     i!=m_PluginVec.end();)
	{
		if ((*i)->Module == path)
		{
			PanelRegistry::Get()->Forget((*i)->ID);
			delete *i;
			i = m_PluginVec.erase(i);
		}
		else i++;
	}
}

bool DeviceClassRegistry::Register(const DeviceClass &device)
{
	if (device.ID < 0 || Find(device.ID)) return false;
	m_PluginVec.push_back(new DeviceClass(device));
	if (!device.Panel.empty() || device.PanelGenerated || PanelRegistry::HasPanelFile(device.ID))
		PanelRegistry::Get()->Offer(device);
	return true;
}

const DeviceClass *DeviceClassRegistry::Find(int ID) const
{
	for (vector<DeviceClass*>::const_iterator i=m_PluginVec.begin();
	     i!=m_PluginVec.end(); i++)
	{
		if ((*i)->ID==ID)
			return *i;
	}
	return NULL;
}

string DeviceClassRegistry::FindIcon(const DeviceClass &device, const string &size, const string &ending) const
{
	if (device.IconName.empty())
		return string();

	return ApplicationPaths::Get()->For(ApplicationPaths::Icons).GetFullPath(
		"hicolor/" + size + "/devices/" + device.IconName + ending);
}
