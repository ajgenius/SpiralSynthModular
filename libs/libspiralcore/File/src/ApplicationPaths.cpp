// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>
#include "ApplicationPaths.h"
#include "Folder.h"
#include "System.h"

#include <algorithm>

using namespace std;
using namespace Spiral::Core;
using Spumoni::Path;
using Spumoni::System;

ApplicationPaths *ApplicationPaths::m_Singleton = NULL;

ApplicationPaths *ApplicationPaths::Get()
{
	if (!m_Singleton)
		m_Singleton = new ApplicationPaths;

	return m_Singleton;
}

void ApplicationPaths::PackUpAndGoHome()
{
	delete m_Singleton;
	m_Singleton = NULL;
}

ApplicationPaths::ApplicationPaths()
{
	SetInstall(SSM_BIN_DIR, SSM_PLUGIN_DIR, SSM_SHARE_DIR);
	SetProgram("");
}

//////////////////////////////////////////////////////////
// Where this copy is

static string Parent(const string &path)
{
	const string::size_type slash = path.rfind('/');
	return slash == string::npos ? string() : path.substr(0, slash);
}

static bool EndsWith(const string &path, const string &ending)
{
	return path.size() >= ending.size() && path.compare(path.size() - ending.size(), ending.size(), ending) == 0;
}

void ApplicationPaths::SetProgram(const string &command)
{
	string program = System::ProgramPath();

	// The shell found it by name, or was told where it is.
	if (program.empty() && !command.empty())
	{
		string list;
		SearchPaths commands;

		if (command.find('/') == string::npos && System::Environment("PATH", list))
		{
			commands.AddList(list);
			program = commands.GetFullPath(command);
		}
		else
			program = command;

		program = System::Resolve(program);
	}

	m_Folder = m_Beside = Parent(program);
	m_Whole.clear();

	// A Mac application has its files in Resources. Any other copy that is
	// all in one folder has them with the program.
	const string contents = Parent(m_Folder);
	if (EndsWith(m_Folder, "/Contents/MacOS") && Path::IsFile(contents + "/Info.plist"))
	{
		m_Whole = contents + "/Resources";
		m_Beside = Parent(Parent(contents));
	}
	else if (!m_Folder.empty() && Path::IsDirectory(m_Folder + "/SpiralPlugins"))
		m_Whole = m_Folder;
}

void ApplicationPaths::SetInstall(const string &bin, const string &plugins, const string &share)
{
	m_Bin = Path::Trimmed(bin);
	m_Plugins = Path::Trimmed(plugins);
	m_Share = Path::Trimmed(share);
}

// One of the build's folders as seen from where the program is now: up as far
// as the two had in common, and down again. It is the same folder until the
// install is moved, or unpacked somewhere else than it was built for.
string ApplicationPaths::Moved(const string &folder) const
{
	if (m_Folder.empty() || folder.empty())
		return string();

	string::size_type common = 0;
	for (string::size_type n = 0; n <= min(m_Bin.size(), folder.size()); ++n)
	{
		const char bin = n < m_Bin.size() ? m_Bin[n] : '/', other = n < folder.size() ? folder[n] : '/';
		if (bin != other)
			break;
		if (bin == '/')
			common = n;
	}

	string moved = m_Folder;
	for (string::size_type n = common; n < m_Bin.size(); ++n)
		if (m_Bin[n] == '/')
			moved = Parent(moved);

	return moved + folder.substr(common);
}

string ApplicationPaths::Installed(const string &name, const string &built) const
{
	const string whole = m_Whole.empty() ? string() : m_Whole + "/" + name, moved = Moved(built);

	if (Path::IsDirectory(whole))
		return whole;

#ifndef _WIN32
	if (!Path::IsDirectory(moved))
		return built;
#endif
	// What MSYS2 calls /usr/local is somewhere else to Windows, where anyone
	// could put a plugin in it.
	return moved;
}

//////////////////////////////////////////////////////////
// Where the user has more

void ApplicationPaths::UsePlugins(const string &folder)
{
	m_UsePlugins = folder;
}

void ApplicationPaths::Configure(Kind kind, const string &list)
{
	m_Configured[kind] = list;
}

void ApplicationPaths::AddConfigured(Kind kind, SearchPaths &paths) const
{
	const vector<string> folders = Path::SplitFolders(m_Configured[kind]);

	for (vector<string>::const_iterator i = folders.begin(); i != folders.end(); ++i)
	{
		const string folder = System::Slashes(*i);

		if (folder == "~" || folder.compare(0, 2, "~/") == 0)
			paths.AddPath(System::HomeFolder() + folder.substr(1));
		else if (System::RootLength(folder))
			paths.AddPath(folder);
		else if (!m_Beside.empty())
			paths.AddPath(m_Beside + "/" + folder);
	}
}

static void AddProgramData(const vector<string> &shares, const string &name, SearchPaths &paths)
{
	for (vector<string>::const_iterator i = shares.begin(); i != shares.end(); ++i)
		paths.AddPath(*i + "/" PACKAGE "/" + name);
}

string ApplicationPaths::SettingsFile() const
{
	return System::SettingsFile(PACKAGE, "spiralmodular");
}

//////////////////////////////////////////////////////////
// All of it, by kind

static void AddUsualLADSPA(SearchPaths &paths)
{
#ifndef _WIN32 // which has no usual place for them
	const string home = System::HomeFolder();
	const string usual[] = {
		"/usr/lib/ladspa", "/usr/local/lib/ladspa", "/usr/lib64/ladspa", "/usr/local/lib64/ladspa",
		home + "/.ladspa", "/Library/Audio/Plug-Ins/LADSPA", home + "/Library/Audio/Plug-Ins/LADSPA"
	};

	for (size_t n = 0; n < sizeof(usual) / sizeof(usual[0]); ++n)
		if (Path::IsDirectory(usual[n]))
			paths.AddPath(usual[n]);
#endif
}

SearchPaths ApplicationPaths::For(Kind kind) const
{
	SearchPaths paths;
	string list;

	switch (kind)
	{
	case Plugins:
		if (!m_UsePlugins.empty())
			return SearchPaths(m_UsePlugins);

		AddConfigured(Plugins, paths);
		AddProgramData(System::UserDataFolders(), "SpiralPlugins", paths);
		paths.AddPath(Installed("SpiralPlugins", m_Plugins));
		break;

	case Backends:
		if (!System::Environment("SSM_BACKEND_PATH", list))
			return For(Plugins);

		paths.AddList(list);
		break;

	// Panel files of the user's own are put before the rest rather than in
	// place of them: the rest are for other devices.
	case Panels:
	{
		if (System::Environment("SSM_PANEL_PATH", list))
			paths.AddList(list);

		AddConfigured(Panels, paths);

		if (!System::HomeFolder().empty())
			paths.AddPath(System::HomeFolder() + "/.spiral/panels");

		const SearchPaths plugins = For(Plugins);
		for (size_t n = 0; n < plugins.Paths().size(); ++n)
			paths.AddPath(plugins.Paths()[n] + "/panels");
		break;
	}

	case LADSPA:
	{
		// Of two plugins with the same ID the first is kept, and the set that
		// comes with the program is the one it was tested with.
		SearchPaths plugins(m_UsePlugins.empty() ? Installed("SpiralPlugins", m_Plugins) : m_UsePlugins);
		plugins.AddPaths(For(Plugins));

		for (size_t n = 0; n < plugins.Paths().size(); ++n)
			if (Path::IsDirectory(plugins.Paths()[n] + "/ladspa"))
				paths.AddPath(plugins.Paths()[n] + "/ladspa");

		AddConfigured(LADSPA, paths);

		if (System::Environment("LADSPA_PATH", list) && !list.empty())
			paths.AddList(list);
		else
			AddUsualLADSPA(paths);
		break;
	}

	case LADSPANames:
		if (System::Environment("LADSPA_RDF_PATH", list))
			paths.AddList(list);
#ifndef _WIN32
		else
			paths.AddList("/usr/share/ladspa/rdf:/usr/local/share/ladspa/rdf");
#endif
		break;

	case Icons:
		AddConfigured(Icons, paths);
		AddProgramData(System::UserDataFolders(), "icons", paths);

		// Plugins from another install have their icons in its share folder,
		// beside one of the folders above them.
		for (string above = Parent(Path::Trimmed(m_UsePlugins)); !above.empty(); above = Parent(above))
			if (Path::IsDirectory(above + "/share/" PACKAGE "/icons"))
			{
				paths.AddPath(above + "/share/" PACKAGE "/icons");
				break;
			}

		paths.AddPath(Installed("icons", m_Share + "/icons"));
		AddProgramData(System::SharedDataFolders(), "icons", paths);
		break;

	// How the files are read is up to the program and not its user, so this
	// is one place or the other. A build that isn't installed has the source's.
	case Schemas:
		if (System::Environment("SSM_SCHEMA_DIR", list))
			return SearchPaths(list);

		paths.AddPath(Installed("schemas", m_Share + "/schemas"));
		paths.AddPath(SPIRALCORE_SCHEMA_DIR);
		break;

	case Examples:
		paths.AddPath(Installed("Examples", m_Share + "/Examples"));
		break;

	case Kinds:
		break;
	}

	return paths;
}
