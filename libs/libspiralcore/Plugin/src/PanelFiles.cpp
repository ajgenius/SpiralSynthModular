// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>
#include "PanelFiles.h"
#include "Folder.h"
#include "JSON.h"

#include <sstream>

using namespace std;
using Spumoni::JSON;

namespace Spiral
{
namespace Core
{

static string Key(const char *kind, long id)
{
	ostringstream key;
	key << kind << ':' << id;

	return key.str();
}

static bool MatchingPorts(const JSON *ports, const vector<string> &actual)
{
	if (!ports || ports->GetType() != JSON::Array || ports->Size() != actual.size())
		return false;

	for (size_t n = 0; n < actual.size(); ++n)
		if (ports->At(n)->GetType() != JSON::String || ports->At(n)->Text() != actual[n])
			return false;
	return true;
}

PanelFiles::PanelFiles(const SearchPaths &paths, const vector<string> *ladspaPorts)
{
	const vector<string> &folders = paths.Paths();

	for (size_t f = 0; f < folders.size(); ++f)
	{
		vector<string> names;
		Spumoni::Path::List(folders[f], names);

		for (size_t n = 0; n < names.size(); ++n)
		{
			const string path = folders[f] + "/" + names[n] + "/info.json";

			if (!Spumoni::Path::IsFile(path))
				continue;

			Spumoni::JSONOwner info(Spumoni::ParseJSON(path.c_str()));
			const JSON *target = info.get() && info->GetType() == JSON::Object ? info->Get("for") : NULL;
			const JSON *ui = target ? info->Get("ui") : NULL;

			if (!target || target->GetType() != JSON::Object || !ui || ui->GetType() != JSON::Object)
				continue;

			static const char *const kinds[] = {"device", "ladspa"};

			for (size_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k)
			{
				if (ladspaPorts && string(kinds[k]) == "ladspa" &&
					(!MatchingPorts(target->Get("ports"), *ladspaPorts) ||
					 !ui->Get("panel") || ui->Get("panel")->GetType() != JSON::Object))
					continue;

				const JSON *what = target->Get(kinds[k]);
				long id = 0;

				if (what && what->Integer(id) && !m_Paths.count(Key(kinds[k], id)))
					m_Paths[Key(kinds[k], id)] = path;
			}
		}
	}
}

string PanelFiles::Path(const char *kind, long id) const
{
	const map<string, string>::const_iterator found = m_Paths.find(Key(kind, id));

	return found == m_Paths.end() ? string() : found->second;
}

JSON *PanelFiles::Read(const char *kind, long id, string *path) const
{
	const string file = Path(kind, id);

	if (file.empty())
		return NULL;

	Spumoni::JSONOwner info(Spumoni::ParseJSON(file.c_str()));
	JSON *ui = info.get() && info->GetType() == JSON::Object ? info->Get("ui") : NULL;

	if (!ui || ui->GetType() != JSON::Object)
		return NULL;

	if (path)
		*path = file;

	JSON *panel = ui->Get("panel");
	const JSON *name = info->Get("name");
	const JSON *icon = info->Get("icon");

	if (panel && panel->GetType() == JSON::Object && !panel->Get("title") && name && name->GetType() == JSON::String)
		panel->SetOwned("title", name->Duplicate());

	if (panel && panel->GetType() == JSON::Object && !panel->Get("icon") && icon && icon->GetType() == JSON::String)
		panel->SetOwned("icon", icon->Duplicate());

	return ui->Duplicate();
}

}
}
