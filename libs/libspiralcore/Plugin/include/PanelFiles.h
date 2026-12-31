// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANEL_FILES_H
#define SPIRAL_PANEL_FILES_H

#include <map>
#include <string>
#include <vector>
#include "SearchPaths.h"

namespace Spumoni
{
	class JSON;
}

namespace Spiral
{
namespace Core
{

class PanelFiles
{
public:
	static bool SamePorts(const Spumoni::JSON *ports, const std::vector<std::string> &actual);
	explicit PanelFiles(const SearchPaths &paths, const std::vector<std::string> *ladspaPorts = NULL);

	std::string Path(const char *kind, long id) const;

	Spumoni::JSON *Read(const char *kind, long id, std::string *path = NULL) const;

private:
	void Claim(const Spumoni::JSON &target, const Spumoni::JSON &ui, const std::string &path,
		const std::vector<std::string> *ladspaPorts);

	std::map<std::string, std::string> m_Paths;
};

}
}

#endif
