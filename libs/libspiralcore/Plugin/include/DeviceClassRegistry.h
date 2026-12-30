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

#ifndef SPIRAL_DEVICE_CLASS_REGISTRY_H
#define SPIRAL_DEVICE_CLASS_REGISTRY_H

#include <cstddef>
#include <string>
#include <vector>
#include "PluginManager.h"

class SpiralPlugin;

namespace Spiral
{
namespace Core
{

/* What a device module hands over. It stays the module's own, and is only
   asked for once the loader has found the module's ABI to be ours. What
   the device is, its ID, name, category and panel, is in the manifest. */
struct DeviceDescriptor
{
	const unsigned char *(*Manifest)(size_t *size);
	const char **Icon;
	SpiralPlugin *(*Create)(void);
};

/* The DSP half of the paired slot (0.3.1 split), one per plugin ID. A
   module's is made from its descriptor when the loader accepts it; a
   compiled-in device registers one with no module. GUI<->DSP traffic stays
   on ChannelHandler (libspiralcore mutex trylock). */
struct DeviceClass
{
	int   ID;
	std::string Name;
	std::string Category;
	const char **Icon;
	SpiralPlugin *(*Create)(void);
	std::string Module;
	std::string IconName; // the plugin's own name, which its icon files go by
	SpiralPlugin *(*Build)(const DeviceClass &device);
	std::string Manifest;
	std::string Panel;
	bool PanelGenerated;
	std::string Version;
	std::vector<std::string> Authors;

	DeviceClass() : ID(-1), Icon(NULL), Create(NULL), Build(NULL), PanelGenerated(false) {}

	SpiralPlugin *CreateInstance() const;

	std::string Directory() const
	{
		const std::string &file = Module.empty() ? Manifest : Module;
		const std::string::size_type slash = file.rfind('/');
		return (slash == std::string::npos) ? std::string() : file.substr(0, slash);
	}
};

class BuiltinDevice
{
public:
	typedef const DeviceClass &(*ClassFunction)();

	explicit BuiltinDevice(ClassFunction function);
	static const std::vector<ClassFunction> &All();

private:
	static std::vector<ClassFunction> &List();
};

//////////////////////////////////////////////////////////

/* The device kind: modules are <plugins>/dsp/<X>/<X>_DSP<ext>, and the
   entry returns the module's descriptor. */
class DeviceClassRegistry : public PluginKind
{
public:
	static DeviceClassRegistry *Get();
	static void         PackUpAndGoHome();

	typedef const DeviceDescriptor *(*GetDeviceFn)();

	virtual const char *Name() const { return "device"; }
	virtual const char *Subdirectory() const { return "dsp"; }
	virtual const char *Suffix() const { return "_DSP"; }
	virtual const char *EntrySymbol() const { return "SpiralPlugin_GetDevice"; }
	virtual const char *HostABI() const;
	virtual bool        Accept(void *entry, const std::string &path);
	virtual void        Release(void *entry, const std::string &path);

	unsigned            LoadModules(const SearchPaths &roots);
	unsigned            LoadBuiltins(const std::string &root);
	unsigned            RegisterBuiltins();
	// The first registration of an ID keeps its place.
	bool                Register(const DeviceClass &device);
	static bool         ReadManifest(const unsigned char *data, size_t size, DeviceClass &device, std::string &error);
	const DeviceClass*  Find(int ID) const;
	const std::vector<DeviceClass*> &Classes() const { return m_PluginVec; }

	// Icon folders are laid out like an icon theme, and ApplicationPaths has
	// them. size is a folder of the theme: "scalable", "36x36" and so on.
	std::string         FindIcon(const DeviceClass &device, const std::string &size, const std::string &ending) const;

private:

	DeviceClassRegistry();
	~DeviceClassRegistry();

	std::vector<DeviceClass*> m_PluginVec;
	static DeviceClassRegistry *m_Singleton;
};

}
}

#endif
