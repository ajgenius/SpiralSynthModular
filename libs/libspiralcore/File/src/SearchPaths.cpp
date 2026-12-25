#include "SearchPaths.h"
#include "Folder.h"
#include "System.h"

using namespace std;
using namespace Spiral::Core;
using Spumoni::System;

string SearchPaths::GetFullPath(const string &Filename) const
{
	for (vector<string>::const_iterator i=m_Paths.begin(); i!=m_Paths.end(); i++)
	{
		string file = Spumoni::Path::Join(*i, Filename);
		System::Info found;
		if (System::Inspect(file, true, found))
		{
			return file;
		}
	}
	return string();
}

void SearchPaths::AddPath(const string &Path)
{
	const string path = Spumoni::Path::Trimmed(Path);
	if (path.empty()) return;

	// /usr/lib64 can be /usr/lib by another name.
	const string place = System::Resolve(path);
	for (vector<string>::const_iterator i=m_Paths.begin(); i!=m_Paths.end(); i++)
	{
		if (*i==path || (!place.empty() && System::Resolve(*i)==place)) return;
	}

	m_Paths.push_back(path);
}

void SearchPaths::AddPaths(const SearchPaths &Paths)
{
	for (vector<string>::const_iterator i=Paths.m_Paths.begin(); i!=Paths.m_Paths.end(); i++)
	{
		AddPath(*i);
	}
}

void SearchPaths::AddList(const string &List)
{
	const vector<string> folders = Spumoni::Path::SplitFolders(List);
	for (vector<string>::const_iterator i=folders.begin(); i!=folders.end(); i++)
	{
		AddPath(*i);
	}
}
