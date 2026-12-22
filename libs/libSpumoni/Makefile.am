AUTOMAKE_OPTIONS = foreign subdir-objects
AM_CPPFLAGS = -I$(srcdir)/include
AM_CXXFLAGS = -fPIC

# A libtool convenience library, not a plain archive: libspiralcore lists it in
# LIBADD and libtool then links every object in, in the place a library belongs.
noinst_LTLIBRARIES = libSpumoni.la
libSpumoni_la_SOURCES = \
	include/SpumoniOwner.h include/JSON.h include/detail/JSONReader.h src/JSON.cpp \
	include/Container.h src/Container.cpp src/Containers.cpp \
	include/Directory.h src/Directory.cpp \
	include/File.h src/File.cpp \
	include/Folder.h src/Folder.cpp \
	include/Gzip.h src/Gzip.cpp \
	include/Identity.h src/Identity.cpp \
	include/MemoryFolder.h src/MemoryFolder.cpp \
	include/Package.h src/Package.cpp src/PackageVersion.cpp \
	include/Project.h src/Project.cpp \
	include/SourcePart.h src/SourcePart.cpp \
	include/Store.h include/StoreSHA256.h src/Store.cpp src/StoreSHA256.cpp \
	include/System.h \
	include/Tar.h src/Tar.cpp \
	include/Zip.h src/Zip.cpp

if SPUMONI_WINDOWS
libSpumoni_la_SOURCES += src/WinSystem.cpp
libSpumoni_la_LIBADD = -ladvapi32 -lshell32
else
libSpumoni_la_SOURCES += src/PosixSystem.cpp
endif
