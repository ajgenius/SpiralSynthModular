// SPDX-License-Identifier: GPL-2.0-or-later
// Spumoni::System on Windows.
//
// Every path goes through Wide, which is where UTF-8 becomes what Windows
// takes, and every failure through Failed, which is where GetLastError
// becomes errno.

#define _CRT_RAND_S

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include "System.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>

using namespace std;

namespace Spumoni
{
	namespace
	{
		bool Failed(DWORD reason)
		{
			switch(reason)
			{
				case ERROR_FILE_NOT_FOUND:
				case ERROR_PATH_NOT_FOUND:
				case ERROR_BAD_NETPATH:
				case ERROR_BAD_NET_NAME:
				case ERROR_INVALID_DRIVE:     errno=ENOENT; break;
				case ERROR_FILE_EXISTS:
				case ERROR_ALREADY_EXISTS:    errno=EEXIST; break;
				case ERROR_DIRECTORY:         errno=ENOTDIR; break;
				case ERROR_DIR_NOT_EMPTY:     errno=ENOTEMPTY; break;
				case ERROR_DISK_FULL:
				case ERROR_HANDLE_DISK_FULL:  errno=ENOSPC; break;
				case ERROR_NOT_SAME_DEVICE:   errno=EXDEV; break;
				case ERROR_WRITE_PROTECT:     errno=EROFS; break;
				case ERROR_TOO_MANY_OPEN_FILES: errno=EMFILE; break;
				case ERROR_NOT_ENOUGH_MEMORY: errno=ENOMEM; break;
				case ERROR_INVALID_NAME:
				case ERROR_INVALID_PARAMETER: errno=EINVAL; break;
				case ERROR_ACCESS_DENIED:
				case ERROR_SHARING_VIOLATION:
				case ERROR_LOCK_VIOLATION:    errno=EACCES; break;
				default:                      errno=EIO; break;
			}

			return false;
		}

		bool Failed()
		{
			return Failed(GetLastError());
		}

		// ---- Names --------------------------------------------------------

		// Windows quietly takes some names for something else: "a." is "a",
		// "a:b" is a stream inside "a", and "NUL" or "com1.wav" is a device.
		// A package from elsewhere can hold any of them, so they are refused.
		bool HonestName(const string &name)
		{
			if(name.empty() || name=="." || name=="..") return true;

			for(size_t i=0;i<name.size();++i)
				if((unsigned char)name[i]<32 || strchr("<>:\"|?*",name[i])) return false;

			const char last=name[name.size()-1];
			if(last=='.' || last==' ') return false;

			string stem=name.substr(0,name.find('.'));
			while(!stem.empty() && stem[stem.size()-1]==' ') stem.erase(stem.size()-1);
			for(size_t i=0;i<stem.size();++i)
				if(stem[i]>='a' && stem[i]<='z') stem[i]=(char)(stem[i]-'a'+'A');

			if(stem=="CON" || stem=="PRN" || stem=="AUX" || stem=="NUL") return false;

			const string port=stem.substr(0,3);
			return !(stem.size()==4 && (port=="COM" || port=="LPT") && stem[3]>='1' && stem[3]<='9');
		}

		bool HonestPath(const string &path)
		{
			size_t start=System::RootLength(path);
			while(start<path.size())
			{
				const size_t slash=min(path.find('/',start),path.size());
				if(!HonestName(path.substr(start,slash-start))) return false;

				start=slash+1;
			}

			return true;
		}

		wstring Widen(const string &text)
		{
			const int size=(int)text.size();
			const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),size,NULL,0);
			if(count<=0) return wstring();

			wstring wide(count,L'\0');
			MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),size,&wide[0],count);
			return wide;
		}

		string Narrow(const wstring &wide)
		{
			const int size=(int)wide.size();
			const int count=WideCharToMultiByte(CP_UTF8,0,wide.data(),size,NULL,0,NULL,NULL);
			if(count<=0) return string();

			string text(count,'\0');
			WideCharToMultiByte(CP_UTF8,0,wide.data(),size,&text[0],count,NULL,NULL);
			return text;
		}

		// Windows' own words for a failure.
		string Words(DWORD reason)
		{
			wchar_t *found=NULL;
			const DWORD count=FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|
				FORMAT_MESSAGE_IGNORE_INSERTS,NULL,reason,0,reinterpret_cast<wchar_t *>(&found),0,NULL);
			string words=Narrow(wstring(found ? found : L"",count));
			LocalFree(found);

			while(!words.empty() && strchr("\r\n .",words[words.size()-1])) words.erase(words.size()-1);
			return words.empty() ? "it can't be opened" : words;
		}

		// The path as the calls below take it, in full. False when it is not
		// one Windows would use as written.
		bool Wide(const string &given, wstring &wide)
		{
			const string path=System::Slashes(given);
			const wstring asked=HonestPath(path) ? Widen(path) : wstring();
			const DWORD room=asked.empty() ? 0 : GetFullPathNameW(asked.c_str(),0,NULL,NULL);
			if(!room) return Failed(path.empty() ? ERROR_PATH_NOT_FOUND : ERROR_INVALID_NAME);

			wide.assign(room,L'\0');
			wide.resize(GetFullPathNameW(asked.c_str(),room,&wide[0],NULL));

			// Past MAX_PATH, less the 8.3 name a directory must leave room for,
			// only the prefixed form works.
			if(wide.size()>=MAX_PATH-12)
				wide=wide.compare(0,2,L"\\\\")==0 ? L"\\\\?\\UNC\\"+wide.substr(2) : L"\\\\?\\"+wide;

			return true;
		}

		// ---- Handles ------------------------------------------------------

		// Others may do as they like with a file while we have it open, as on
		// Unix: rename it, or remove it.
		const DWORD kShareAll=FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE;

		// Windows opens a link itself only when asked to, and only then can a
		// directory's handle be had at all.
		const DWORD kLinkItself=FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT;

		// A symbolic link or a junction. Cloud files are "reparse points" too,
		// and are the files they look like.
		bool IsLink(const wstring &path, DWORD attributes)
		{
			if(!(attributes&FILE_ATTRIBUTE_REPARSE_POINT)) return false;

			WIN32_FIND_DATAW found;
			const HANDLE search=FindFirstFileW(path.c_str(),&found);
			if(search==INVALID_HANDLE_VALUE) return true;

			FindClose(search);
			return IsReparseTagNameSurrogate(found.dwReserved0);
		}

		bool Describe(HANDLE handle, System::Info &status)
		{
			// Anything that is not on a disk: a pipe, a console, a device.
			if(GetFileType(handle)!=FILE_TYPE_DISK)
			{
				status.Type=System::Special;
				status.Size=0;
				return true;
			}

			BY_HANDLE_FILE_INFORMATION info;
			if(!GetFileInformationByHandle(handle,&info)) return Failed();

			status.Type=info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY ? System::Directory : System::RegularFile;
			status.Size=((uint64_t)info.nFileSizeHigh<<32)|info.nFileSizeLow;
			return true;
		}

		// A stream over a handle just opened, which it takes over.
		FILE *Stream(HANDLE handle, const char *mode)
		{
			if(handle==INVALID_HANDLE_VALUE)
			{
				Failed();
				return NULL;
			}

			const bool plus=strchr(mode,'+')!=NULL;
			const int flags=_O_BINARY|(mode[0]=='r' && !plus ? _O_RDONLY : 0)|(mode[0]=='a' ? _O_APPEND : 0);
			const int descriptor=_open_osfhandle((intptr_t)handle,flags);
			if(descriptor<0)
			{
				CloseHandle(handle);
				return NULL;
			}

			FILE *file=_fdopen(descriptor,mode);
			if(!file) _close(descriptor);
			return file;
		}

		FILE *OpenStream(const string &path, const char *mode, DWORD access, DWORD how, DWORD attributes)
		{
			wstring wide;
			if(!Wide(path,wide)) return NULL;

			return Stream(CreateFileW(wide.c_str(),access,kShareAll,NULL,how,attributes,NULL),mode);
		}

		// Rename as Unix does, over a file somebody still has open. Windows 10
		// and later, and only on NTFS; the older headers don't have it either.
		bool ReplaceOpen(const wstring &from, const wstring &to)
		{
			struct RenameInfo
			{
				DWORD Flags;
				HANDLE RootDirectory;
				DWORD FileNameLength;
				WCHAR FileName[1];
			};

			const FILE_INFO_BY_HANDLE_CLASS fileRenameInfoEx=(FILE_INFO_BY_HANDLE_CLASS)22;
			const DWORD replaceIfExists=1,posixSemantics=2;

			const HANDLE file=CreateFileW(from.c_str(),DELETE|SYNCHRONIZE,kShareAll,NULL,OPEN_EXISTING,kLinkItself,NULL);
			if(file==INVALID_HANDLE_VALUE) return false;

			const size_t bytes=to.size()*sizeof(WCHAR);
			vector<char> room(sizeof(RenameInfo)+bytes);
			RenameInfo *info=(RenameInfo*)&room[0];
			info->Flags=replaceIfExists|posixSemantics;
			info->FileNameLength=(DWORD)bytes;
			memcpy(info->FileName,to.data(),bytes);

			const bool ok=SetFileInformationByHandle(file,fileRenameInfoEx,info,(DWORD)room.size())!=0;
			CloseHandle(file);
			return ok;
		}

		// The true path of something open, every link on the way followed.
		string PathOf(HANDLE handle)
		{
			wstring found(32768,L'\0');
			found.resize(GetFinalPathNameByHandleW(handle,&found[0],(DWORD)found.size(),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS));

			if(found.compare(0,8,L"\\\\?\\UNC\\")==0) found.replace(0,8,L"\\\\");
			else if(found.compare(0,4,L"\\\\?\\")==0) found.erase(0,4);
			return System::Slashes(Narrow(found));
		}

		// Fill in the last six characters until nothing has the name.
		template <class Make> bool Unique(string &pattern, Make &make)
		{
			static const char letters[]="abcdefghijklmnopqrstuvwxyz0123456789";
			string name=pattern;

			for(int tries=0;tries<1000;++tries)
			{
				unsigned char bytes[6];
				System::Random(bytes,sizeof(bytes));
				for(size_t i=0;i<6;++i) name[name.size()-6+i]=letters[bytes[i]%36];

				if(make(name))
				{
					pattern=name;
					return true;
				}

				if(errno!=EEXIST) return false;
			}

			return false;
		}

		struct MakeFile
		{
			FILE *Made;
			MakeFile():Made(NULL) {}
			bool operator()(const string &name)
			{
				Made=OpenStream(name,"wb+",GENERIC_READ|GENERIC_WRITE,CREATE_NEW,FILE_ATTRIBUTE_NORMAL);
				return Made!=NULL;
			}
		};

		struct MakeFolder
		{
			bool operator()(const string &name) { return System::MakeDirectory(name); }
		};
	}

	// ---- By path ----------------------------------------------------------

	string System::Slashes(const string &path)
	{
		string result=path;
		replace(result.begin(),result.end(),'\\','/');
		return result;
	}

	// "C:/", "C:" (where that drive happens to be), "/", or "//server/share/".
	size_t System::RootLength(const string &path)
	{
		if(path.size()>=2 && path[1]==':') return path.size()>2 && path[2]=='/' ? 3 : 2;
		if(path.empty() || path[0]!='/') return 0;
		if(path.size()<3 || path[1]!='/' || path[2]=='/') return 1;

		const size_t server=path.find('/',2);
		const size_t share=server==string::npos ? server : path.find('/',server+1);
		return share==string::npos ? path.size() : share+1;
	}

	bool System::Inspect(const string &path, bool follow, Info &status)
	{
		wstring wide;
		if(!Wide(path,wide)) return false;

		WIN32_FILE_ATTRIBUTE_DATA found;
		if(!GetFileAttributesExW(wide.c_str(),GetFileExInfoStandard,&found)) return Failed();

		if(!IsLink(wide,found.dwFileAttributes))
		{
			status.Type=found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY ? Directory : RegularFile;
			status.Size=((uint64_t)found.nFileSizeHigh<<32)|found.nFileSizeLow;
			return true;
		}

		if(!follow)
		{
			status.Type=Special;
			status.Size=0;
			return true;
		}

		const HANDLE target=CreateFileW(wide.c_str(),0,kShareAll,NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,NULL);
		if(target==INVALID_HANDLE_VALUE) return Failed();

		const bool ok=Describe(target,status);
		CloseHandle(target);
		return ok;
	}

	bool System::Inspect(FILE *file, Info &status)
	{
		return Describe((HANDLE)_get_osfhandle(_fileno(file)),status);
	}

	bool System::List(const string &path, vector<string> &names)
	{
		names.clear();
		wstring wide;
		if(!Wide(path,wide)) return false;

		WIN32_FIND_DATAW item;
		const wstring everything=wide+(wide[wide.size()-1]==L'\\' ? L"*" : L"\\*");
		const HANDLE search=FindFirstFileW(everything.c_str(),&item);
		if(search==INVALID_HANDLE_VALUE)
		{
			// The top of an empty drive has not even "." in it.
			Info status;
			const DWORD reason=GetLastError();
			return (reason==ERROR_FILE_NOT_FOUND && Inspect(path,true,status) && status.Type==Directory)
				|| Failed(reason);
		}

		do
		{
			const string name=Narrow(item.cFileName);
			if(name!="." && name!="..") names.push_back(name);
		}
		while(FindNextFileW(search,&item));

		const DWORD reason=GetLastError();
		FindClose(search);
		return reason==ERROR_NO_MORE_FILES || Failed(reason);
	}

	// Private because the folder above it is: the user's own, or their
	// temporary one.
	bool System::MakeDirectory(const string &path)
	{
		wstring wide;
		return Wide(path,wide) && (CreateDirectoryW(wide.c_str(),NULL) || Failed());
	}

	bool System::RemoveEmptyDirectory(const string &path)
	{
		wstring wide;
		return Wide(path,wide) && (RemoveDirectoryW(wide.c_str()) || Failed());
	}

	bool System::RemoveFile(const string &path)
	{
		wstring wide;
		if(!Wide(path,wide)) return false;

		const DWORD attributes=GetFileAttributesW(wide.c_str());
		if(attributes==INVALID_FILE_ATTRIBUTES) return Failed();

		// A link to a directory is a directory here, and goes as one.
		if(attributes&FILE_ATTRIBUTE_DIRECTORY)
		{
			if(!IsLink(wide,attributes)) return Failed(ERROR_ACCESS_DENIED);

			return RemoveDirectoryW(wide.c_str()) || Failed();
		}

		// Unix removes a read-only file from a directory it may write to.
		if(attributes&FILE_ATTRIBUTE_READONLY)
			SetFileAttributesW(wide.c_str(),attributes&~FILE_ATTRIBUTE_READONLY);

		return DeleteFileW(wide.c_str()) || Failed();
	}

	bool System::Replace(const string &from, const string &to)
	{
		wstring old,next;
		return Wide(from,old) && Wide(to,next)
			&& (ReplaceOpen(old,next)
				|| MoveFileExW(old.c_str(),next.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)
				|| Failed());
	}

	FILE *System::MakeTemporaryFile(string &pattern)
	{
		MakeFile make;
		Unique(pattern,make);
		return make.Made;
	}

	bool System::MakeTemporaryDirectory(string &pattern)
	{
		MakeFolder make;
		return Unique(pattern,make);
	}

	string System::TemporaryRoot()
	{
		wchar_t path[MAX_PATH+1];
		const DWORD size=GetTempPathW(MAX_PATH+1,path);
		return size && size<=MAX_PATH ? Slashes(Narrow(wstring(path,size))) : ".";
	}

	string System::Resolve(const string &path)
	{
		wstring wide;
		if(!Wide(path,wide)) return string();

		const HANDLE file=CreateFileW(wide.c_str(),0,kShareAll,NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,NULL);
		if(file==INVALID_HANDLE_VALUE)
		{
			Failed();
			return string();
		}

		const string found=PathOf(file);
		CloseHandle(file);
		return found;
	}

	bool System::SameFile(const string &one, const string &other)
	{
		const string *names[2]={&one,&other};
		HANDLE files[2]={INVALID_HANDLE_VALUE,INVALID_HANDLE_VALUE};
		BY_HANDLE_FILE_INFORMATION found[2];
		bool known=true;

		// Both open at once: a file's number only holds while it is.
		for(int n=0;known && n<2;++n)
		{
			wstring wide;
			if(Wide(*names[n],wide))
				files[n]=CreateFileW(wide.c_str(),0,kShareAll,NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,NULL);
			known=files[n]!=INVALID_HANDLE_VALUE && GetFileInformationByHandle(files[n],&found[n])!=0;
		}

		for(int n=0;n<2;++n)
			if(files[n]!=INVALID_HANDLE_VALUE) CloseHandle(files[n]);

		return known && found[0].dwVolumeSerialNumber==found[1].dwVolumeSerialNumber
			&& found[0].nFileIndexHigh==found[1].nFileIndexHigh && found[0].nFileIndexLow==found[1].nFileIndexLow;
	}

	bool System::IgnoresCase()
	{
		return true;
	}

	// A drive has a ':' of its own.
	char System::ListSeparator()
	{
		return ';';
	}

	// ---- Libraries --------------------------------------------------------

	void *System::OpenLibrary(const string &path, string &error)
	{
		wstring wide;
		if(!Wide(path,wide))
		{
			error=strerror(errno);
			return NULL;
		}

		// Windows stops the program and puts up a message of its own about a
		// library that needs one it can't find, unless told not to. The last
		// flag lets a library bring others with it, in its own folder, but then
		// the program's isn't looked in, so that is asked for second.
		const UINT mode=SetErrorMode(SEM_FAILCRITICALERRORS);
		SetErrorMode(mode|SEM_FAILCRITICALERRORS);
		HMODULE library=LoadLibraryExW(wide.c_str(),NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
		if(!library && GetLastError()==ERROR_MOD_NOT_FOUND) library=LoadLibraryW(wide.c_str());
		const DWORD reason=GetLastError();
		SetErrorMode(mode);

		if(!library) error=Words(reason);
		return library;
	}

	void *System::FindSymbol(void *library, const char *name)
	{
		return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(library),name));
	}

	void System::CloseLibrary(void *library)
	{
		FreeLibrary(static_cast<HMODULE>(library));
	}

	// ---- Streams ----------------------------------------------------------

	FILE *System::Open(const string &path, const char *mode)
	{
		const bool plus=strchr(mode,'+')!=NULL;
		if(mode[0]=='r') return OpenStream(path,mode,plus ? GENERIC_READ|GENERIC_WRITE : GENERIC_READ,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL);
		if(mode[0]=='a') return OpenStream(path,mode,plus ? GENERIC_READ|FILE_APPEND_DATA : FILE_APPEND_DATA,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL);

		return OpenStream(path,mode,plus ? GENERIC_READ|GENERIC_WRITE : GENERIC_WRITE,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL);
	}

	FILE *System::OpenUnlinked(const string &path)
	{
		Info status;
		if(!Inspect(path,false,status)) return NULL;

		// What the call would open is the link itself, which has no bytes.
		if(status.Type==Special)
		{
			errno=ELOOP;
			return NULL;
		}

		return OpenStream(path,"rb",GENERIC_READ,OPEN_EXISTING,kLinkItself);
	}

	FILE *System::CreateNew(const string &path)
	{
		return OpenStream(path,"wb",GENERIC_WRITE,CREATE_NEW,FILE_ATTRIBUTE_NORMAL);
	}

	bool System::Seek(FILE *file, uint64_t offset, int from)
	{
		return _fseeki64(file,(__int64)offset,from)==0;
	}

	bool System::Tell(FILE *file, uint64_t &offset)
	{
		const __int64 where=_ftelli64(file);
		if(where<0) return false;

		offset=(uint64_t)where;
		return true;
	}

	bool System::Sync(FILE *file)
	{
		return fflush(file)==0 && _commit(_fileno(file))==0;
	}

	int System::Descriptor(FILE *file)
	{
		if(!file) return -1;

		const int descriptor=_dup(_fileno(file));
		const int reason=errno;
		fclose(file);
		errno=reason;
		return descriptor;
	}

	void System::Close(int descriptor)
	{
		_close(descriptor);
	}

	// ---- The rest ---------------------------------------------------------

	void System::Random(void *bytes, size_t size)
	{
		for(size_t i=0;i<size;++i)
		{
			unsigned int value=0;
			if(rand_s(&value)!=0) value=(unsigned int)(GetTickCount()*2654435761u+i)>>11;

			((unsigned char*)bytes)[i]=(unsigned char)value;
		}
	}

	string System::UserName()
	{
		wchar_t name[256];
		DWORD size=256;
		return GetUserNameW(name,&size) && size ? Narrow(wstring(name,size-1)) : string();
	}

	bool System::Environment(const char *name, string &value)
	{
		wstring wide;
		for(const char *c=name;*c;++c) wide+=wchar_t(*c);

		// The size it answers with counts the ending only while it doesn't fit.
		vector<wchar_t> found(1);
		SetLastError(ERROR_SUCCESS);
		DWORD size=GetEnvironmentVariableW(wide.c_str(),&found[0],1);
		while(size>=found.size())
		{
			found.resize(size+1);
			SetLastError(ERROR_SUCCESS);
			size=GetEnvironmentVariableW(wide.c_str(),&found[0],DWORD(found.size()));
		}
		if(!size && GetLastError()==ERROR_ENVVAR_NOT_FOUND) return false;

		value=Narrow(wstring(&found[0],size));
		return true;
	}

	// main is given them in the local code page, which has no way to say most
	// names, so they are taken from the command line again.
	void System::Arguments(int &count, char **&arguments)
	{
		static vector<string> kept;
		static vector<char *> pointers;

		int found=0;
		wchar_t **wide=CommandLineToArgvW(GetCommandLineW(),&found);
		if(!wide) return;

		kept.clear();
		for(int i=0;i<found;++i) kept.push_back(Narrow(wide[i]));
		LocalFree(wide);

		pointers.clear();
		for(int i=0;i<found;++i)
		{
			kept[i].push_back('\0');
			pointers.push_back(&kept[i][0]);
		}
		pointers.push_back(NULL);

		count=found;
		arguments=&pointers[0];
	}

	// ---- Places -----------------------------------------------------------

	string System::ProgramPath()
	{
		// It fills whatever room there is, and only then says it wasn't enough.
		vector<wchar_t> path(MAX_PATH);
		DWORD size;
		while((size=GetModuleFileNameW(NULL,&path[0],DWORD(path.size())))>=path.size()) path.resize(path.size()*2);

		return size ? Resolve(Slashes(Narrow(wstring(&path[0],size)))) : string();
	}

	string System::HomeFolder()
	{
		string home;
		return Environment("USERPROFILE",home) ? Slashes(home) : string();
	}

	vector<string> System::UserDataFolders()
	{
		vector<string> folders;
		string data;

		if(Environment("APPDATA",data) && !data.empty()) folders.push_back(Slashes(data));
		else if(!HomeFolder().empty()) folders.push_back(HomeFolder()+"/AppData/Roaming");

		return folders;
	}

	vector<string> System::SharedDataFolders()
	{
		string data;
		return Environment("ProgramData",data) && !data.empty() ? vector<string>(1,Slashes(data)) : vector<string>();
	}

	string System::SettingsFile(const string &program, const string &name)
	{
		const vector<string> folders=UserDataFolders();
		return folders.empty() ? string() : folders[0]+"/"+program+"/"+name+".ini";
	}

	bool System::UTC(time_t when, struct tm &result)
	{
		// Each thread has its own here, so this is as safe as gmtime_r.
		const struct tm *found=gmtime(&when);
		if(!found) return false;

		result=*found;
		return true;
	}

	// ---- A pinned directory -----------------------------------------------

	// There are no calls that take a name inside an open directory. But while
	// one is open without FILE_SHARE_DELETE nobody can rename or remove it, or
	// any directory above it, so its path stays the way to it.
	namespace
	{
		bool Pin(const string &path, intptr_t &handle, string &pinned)
		{
			wstring wide;
			if(!Wide(path,wide)) return false;

			const HANDLE next=CreateFileW(wide.c_str(),FILE_LIST_DIRECTORY,FILE_SHARE_READ|FILE_SHARE_WRITE,
				NULL,OPEN_EXISTING,kLinkItself,NULL);
			if(next==INVALID_HANDLE_VALUE) return Failed();

			BY_HANDLE_FILE_INFORMATION info;
			const bool known=GetFileInformationByHandle(next,&info)!=0;
			if(!known || !(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || IsLink(wide,info.dwFileAttributes))
			{
				CloseHandle(next);
				return Failed(ERROR_DIRECTORY);
			}

			if(handle!=-1) CloseHandle((HANDLE)handle);
			handle=(intptr_t)next;
			pinned=PathOf(next);
			return true;
		}
	}

	PinnedDirectory::PinnedDirectory():m_Handle(-1)
	{
	}

	PinnedDirectory::~PinnedDirectory()
	{
		if(m_Handle!=-1) CloseHandle((HANDLE)m_Handle);
	}

	bool PinnedDirectory::Open(const string &path)
	{
		return Pin(path,m_Handle,m_Path);
	}

	bool PinnedDirectory::OpenChild(const PinnedDirectory &parent, const string &name)
	{
		return Pin(parent.m_Path+"/"+name,m_Handle,m_Path);
	}

	bool PinnedDirectory::IsOpen() const
	{
		return m_Handle!=-1;
	}

	bool PinnedDirectory::MakeDirectory(const string &name) const
	{
		return System::MakeDirectory(m_Path+"/"+name);
	}

	bool PinnedDirectory::RemoveFile(const string &name) const
	{
		return System::RemoveFile(m_Path+"/"+name);
	}

	// Windows has no such call for a directory, and NTFS journals its names.
	bool PinnedDirectory::Sync() const
	{
		return true;
	}

	FILE *PinnedDirectory::OpenFile(const string &name) const
	{
		return System::OpenUnlinked(m_Path+"/"+name);
	}

	FILE *PinnedDirectory::CreateReadOnly(const string &name) const
	{
		return OpenStream(m_Path+"/"+name,"wb+",GENERIC_READ|GENERIC_WRITE,CREATE_NEW,FILE_ATTRIBUTE_READONLY);
	}

	// Without MOVEFILE_REPLACE_EXISTING a move never replaces what is there.
	bool PinnedDirectory::MoveNew(const string &name, const PinnedDirectory &to, const string &newName) const
	{
		wstring from,next;
		return Wide(m_Path+"/"+name,from) && Wide(to.m_Path+"/"+newName,next)
			&& (MoveFileExW(from.c_str(),next.c_str(),MOVEFILE_WRITE_THROUGH) || Failed());
	}

} // namespace Spumoni
