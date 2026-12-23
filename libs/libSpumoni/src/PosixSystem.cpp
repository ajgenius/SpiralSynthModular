// SPDX-License-Identifier: GPL-2.0-or-later
// Spumoni::System on Unix: Linux, the BSDs and macOS.

#include "System.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__FreeBSD__) || defined(__DragonFly__)
#include <sys/sysctl.h>
#endif

using namespace std;

namespace Spumoni
{
	namespace
	{
		System::Info Described(const struct stat &st)
		{
			System::Info status;
			status.Type=S_ISREG(st.st_mode) ? System::RegularFile :
				S_ISDIR(st.st_mode) ? System::Directory : System::Special;
			status.Size=(uint64_t)st.st_size;
			return status;
		}

		// A stream over a descriptor just opened, which it takes over.
		FILE *Stream(int descriptor, const char *mode)
		{
			if(descriptor<0) return NULL;

			FILE *file=fdopen(descriptor,mode);
			if(!file)
			{
				const int reason=errno;
				close(descriptor);
				errno=reason;
			}

			return file;
		}
	}

	// ---- By path ----------------------------------------------------------

	string System::Slashes(const string &path)
	{
		return path;
	}

	size_t System::RootLength(const string &path)
	{
		return !path.empty() && path[0]=='/' ? 1 : 0;
	}

	bool System::Inspect(const string &path, bool follow, Info &status)
	{
		struct stat st;
		if((follow ? stat(path.c_str(),&st) : lstat(path.c_str(),&st))!=0) return false;

		status=Described(st);
		return true;
	}

	bool System::Inspect(FILE *file, Info &status)
	{
		struct stat st;
		if(fstat(fileno(file),&st)!=0) return false;

		status=Described(st);
		return true;
	}

	bool System::List(const string &path, vector<string> &names)
	{
		names.clear();
		DIR *dir=opendir(path.c_str());
		if(!dir) return false;

		struct dirent *item;
		while((item=readdir(dir))!=NULL)
			if(strcmp(item->d_name,".")&&strcmp(item->d_name,"..")) names.push_back(item->d_name);

		closedir(dir);
		return true;
	}

	bool System::MakeDirectory(const string &path)
	{
		return mkdir(path.c_str(),0700)==0;
	}

	bool System::RemoveEmptyDirectory(const string &path)
	{
		return rmdir(path.c_str())==0;
	}

	bool System::RemoveFile(const string &path)
	{
		return unlink(path.c_str())==0;
	}

	bool System::Replace(const string &from, const string &to)
	{
		return rename(from.c_str(),to.c_str())==0;
	}

	FILE *System::MakeTemporaryFile(string &pattern)
	{
		vector<char> name(pattern.begin(),pattern.end()); name.push_back(0);
		FILE *file=Stream(mkstemp(&name[0]),"wb+");
		pattern=&name[0];
		return file;
	}

	bool System::MakeTemporaryDirectory(string &pattern)
	{
		vector<char> name(pattern.begin(),pattern.end()); name.push_back(0);
		if(!mkdtemp(&name[0])) return false;

		pattern=&name[0];
		return true;
	}

	string System::TemporaryRoot()
	{
		const char *env=getenv("TMPDIR");
		return env&&*env ? env : "/tmp";
	}

	string System::Resolve(const string &path)
	{
	#ifndef PATH_MAX
		char buf[4096];
	#else
		char buf[PATH_MAX];
	#endif
		return realpath(path.c_str(), buf) ? string(buf) : string();
	}

	bool System::SameFile(const string &one, const string &other)
	{
		struct stat a,b;
		return stat(one.c_str(),&a)==0 && stat(other.c_str(),&b)==0
			&& a.st_dev==b.st_dev && a.st_ino==b.st_ino;
	}

	bool System::IgnoresCase()
	{
	#if defined(__APPLE__)
		return true;
	#else
		return false;
	#endif
	}

	char System::ListSeparator()
	{
		return ':';
	}

	// ---- Libraries --------------------------------------------------------

	void *System::OpenLibrary(const string &path, string &error)
	{
		void *library=dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL);
		if(!library)
		{
			const char *reason=dlerror();
			error=reason ? reason : "it can't be opened";
		}

		return library;
	}

	void *System::FindSymbol(void *library, const char *name)
	{
		return dlsym(library,name);
	}

	void System::CloseLibrary(void *library)
	{
		dlclose(library);
	}

	// ---- Streams ----------------------------------------------------------

	FILE *System::Open(const string &path, const char *mode)
	{
		return fopen(path.c_str(),mode);
	}

	FILE *System::OpenUnlinked(const string &path)
	{
		return Stream(open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC),"rb");
	}

	FILE *System::CreateNew(const string &path)
	{
		return Stream(open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600),"wb");
	}

	bool System::Seek(FILE *file, uint64_t offset, int from)
	{
		return fseeko(file,(off_t)offset,from)==0;
	}

	bool System::Tell(FILE *file, uint64_t &offset)
	{
		const off_t where=ftello(file);
		if(where<0) return false;

		offset=(uint64_t)where;
		return true;
	}

	bool System::Sync(FILE *file)
	{
		return fflush(file)==0 && fsync(fileno(file))==0;
	}

	int System::Descriptor(FILE *file)
	{
		if(!file) return -1;

		const int descriptor=dup(fileno(file));
		const int reason=errno;
		fclose(file);
		errno=reason;
		return descriptor;
	}

	void System::Close(int descriptor)
	{
		close(descriptor);
	}

	// ---- The rest ---------------------------------------------------------

	void System::Random(void *bytes, size_t size)
	{
		FILE *random=fopen("/dev/urandom","rb");
		bool haveRandom=random&&fread(bytes,1,size,random)==size;
		if(random) fclose(random);
		if(haveRandom) return;

		static uint64_t sequence=0;
		struct timeval now;gettimeofday(&now,NULL);
		uint64_t state=((uint64_t)now.tv_sec<<32)^(uint64_t)now.tv_usec^
			((uint64_t)getpid()<<16)^(++sequence);
		for(size_t i=0;i<size;++i)
		{
			state^=state<<13;state^=state>>7;state^=state<<17;
			((unsigned char*)bytes)[i]=(unsigned char)(state>>((i&7)*8));
		}
	}

	string System::UserName()
	{
		struct passwd *user = getpwuid(getuid());
		if (user && user->pw_name && *user->pw_name)
			return user->pw_name;
		const char *environment = getenv("USER");
		return environment ? environment : "";
	}

	bool System::Environment(const char *name, string &value)
	{
		const char *found=getenv(name);
		if(!found) return false;

		value=found;
		return true;
	}

	// main has them as they were typed.
	void System::Arguments(int &, char **&)
	{
	}

	// ---- Places -----------------------------------------------------------

	string System::ProgramPath()
	{
	#if defined(__APPLE__)
		uint32_t size=0;
		_NSGetExecutablePath(NULL,&size);
		vector<char> path(size+1);
		return _NSGetExecutablePath(&path[0],&size)==0 ? Resolve(&path[0]) : string();
	#elif defined(__FreeBSD__) || defined(__DragonFly__)
		int which[]={CTL_KERN,KERN_PROC,KERN_PROC_PATHNAME,-1};
		char path[PATH_MAX];
		size_t size=sizeof(path);
		return sysctl(which,4,path,&size,NULL,0)==0 && size ? Resolve(path) : string();
	#else
		return Resolve("/proc/self/exe");
	#endif
	}

	string System::HomeFolder()
	{
		const char *home=getenv("HOME");
		if(home && *home) return home;

		const struct passwd *user=getpwuid(getuid());
		return user && user->pw_dir ? user->pw_dir : "";
	}

	vector<string> System::UserDataFolders()
	{
		vector<string> folders;
		const string home=HomeFolder();

	#if defined(__APPLE__)
		if(!home.empty()) folders.push_back(home+"/Library/Application Support");
	#endif

		string data;
		if(Environment("XDG_DATA_HOME",data) && !data.empty()) folders.push_back(data);
		else if(!home.empty()) folders.push_back(home+"/.local/share");

		return folders;
	}

	vector<string> System::SharedDataFolders()
	{
		vector<string> folders;

	#if defined(__APPLE__)
		folders.push_back("/Library/Application Support");
	#endif

		string list;
		if(!Environment("XDG_DATA_DIRS",list) || list.empty()) list="/usr/local/share:/usr/share";

		istringstream shares(list);
		for(string share;getline(shares,share,ListSeparator());)
			if(!share.empty()) folders.push_back(share);

		return folders;
	}

	string System::SettingsFile(const string &, const string &name)
	{
		return HomeFolder()+"/."+name;
	}

	bool System::UTC(time_t when, struct tm &result)
	{
		return gmtime_r(&when,&result)!=NULL;
	}

	// ---- A pinned directory -----------------------------------------------

	namespace
	{
		const int kPinned=O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC;

		// Take over a directory just opened, letting go of the one before.
		bool Pin(int next, intptr_t &handle)
		{
			if(next<0) return false;

			if(handle>=0) close((int)handle);
			handle=next;
			return true;
		}
	}

	PinnedDirectory::PinnedDirectory():m_Handle(-1)
	{
	}

	PinnedDirectory::~PinnedDirectory()
	{
		if(m_Handle>=0) close((int)m_Handle);
	}

	bool PinnedDirectory::Open(const string &path)
	{
		return Pin(open(path.c_str(),kPinned),m_Handle);
	}

	bool PinnedDirectory::OpenChild(const PinnedDirectory &parent, const string &name)
	{
		return Pin(openat((int)parent.m_Handle,name.c_str(),kPinned),m_Handle);
	}

	bool PinnedDirectory::IsOpen() const
	{
		return m_Handle>=0;
	}

	bool PinnedDirectory::MakeDirectory(const string &name) const
	{
		return mkdirat((int)m_Handle,name.c_str(),0700)==0;
	}

	bool PinnedDirectory::RemoveFile(const string &name) const
	{
		return unlinkat((int)m_Handle,name.c_str(),0)==0;
	}

	bool PinnedDirectory::Sync() const
	{
		return fsync((int)m_Handle)==0;
	}

	FILE *PinnedDirectory::OpenFile(const string &name) const
	{
		return Stream(openat((int)m_Handle,name.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC),"rb");
	}

	FILE *PinnedDirectory::CreateReadOnly(const string &name) const
	{
		return Stream(openat((int)m_Handle,name.c_str(),O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0400),"wb+");
	}

	// linkat never replaces what is there, as rename would.
	bool PinnedDirectory::MoveNew(const string &name, const PinnedDirectory &to, const string &newName) const
	{
		if(linkat((int)m_Handle,name.c_str(),(int)to.m_Handle,newName.c_str(),0)!=0) return false;

		RemoveFile(name);
		return true;
	}

} // namespace Spumoni
