#include<vector>
#include<string>

#ifndef FLUXUS_SEARCHPATHS
#define FLUXUS_SEARCHPATHS

namespace Spiral
{
namespace Core
{

// Folders to look for a file in, the first of them first.
class SearchPaths
{
public:
	SearchPaths() {}
	SearchPaths(const char *Path) { AddPath(Path); }
	SearchPaths(const std::string &Path) { AddPath(Path); }

	// The first there is of that name, file or folder; empty when there is
	// none. With no name it is the first of the folders themselves.
	std::string GetFullPath(const std::string &Filename) const;

	// A folder already here keeps the place it has, whatever name it comes by.
	void AddPath(const std::string &Path);
	void AddPaths(const SearchPaths &Paths);
	// Folders written as the system writes a list of them, LADSPA_PATH say.
	void AddList(const std::string &List);

	const std::vector<std::string> &Paths() const { return m_Paths; }

private:
	std::vector<std::string> m_Paths;
};

}
}

#endif
