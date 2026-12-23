// SPDX-License-Identifier: GPL-2.0-or-later
// Spiral::Core::ApplicationPaths — where the program's files are.
//
// Whatever looks for a file asks here, by kind, and is given the folders to
// look in, best first. The places are the same for every kind, and so is
// their order; For says which of them a kind has:
//
//   what was asked for  --PluginPath, SSM_BACKEND_PATH, SSM_PANEL_PATH, SSM_SCHEMA_DIR
//   the settings        the folders under [PATHS]
//   the user's own      ~/.local/share/spiralsynthmodular, and its like
//   this copy's         those it came with, wherever it is now
//   everyone's          /usr/share/spiralsynthmodular, and its like
//
// In each of them a kind has a folder of the same name: SpiralPlugins, icons,
// schemas, Examples. Panels and LADSPA are with the plugins, in panels and ladspa.
#ifndef SPIRAL_APPLICATION_PATHS_H
#define SPIRAL_APPLICATION_PATHS_H

#include "SearchPaths.h"

namespace Spiral
{
namespace Core
{

class ApplicationPaths
{
public:
	enum Kind { Plugins, Backends, Panels, LADSPA, LADSPANames, Icons, Schemas, Examples, Kinds };

	static ApplicationPaths *Get();
	static void PackUpAndGoHome();

	SearchPaths For(Kind kind) const;
	std::string SettingsFile() const;

	// * The only plugins there are, their icons and LADSPA set with them.
	void UsePlugins(const std::string &folder);

	// * Folders from the settings, written as a list. One that starts with ~
	//   is in the home folder, and one that starts nowhere is beside the
	//   program, so that a copy on a stick takes them along.
	void Configure(Kind kind, const std::string &list);
	const std::string &Configured(Kind kind) const { return m_Configured[kind]; }

	// * How the program was started, for a system that can't say which it is.
	void SetProgram(const std::string &command);
	// * Where the build put things: the program, its plugins and the rest.
	void SetInstall(const std::string &bin, const std::string &plugins, const std::string &share);

private:
	ApplicationPaths();

	std::string Moved(const std::string &folder) const;
	std::string Installed(const std::string &name, const std::string &built) const;
	void AddConfigured(Kind kind, SearchPaths &paths) const;

	std::string m_Folder;	// the program's
	std::string m_Beside;	// that, or the folder a Mac application is in
	std::string m_Whole;	// all of the files in one folder; empty when they are installed

	std::string m_Bin, m_Plugins, m_Share;
	std::string m_UsePlugins;
	std::string m_Configured[Kinds];

	static ApplicationPaths *m_Singleton;
};

}
}

#endif
