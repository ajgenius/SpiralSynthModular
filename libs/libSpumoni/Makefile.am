# libSpumoni: the layered package library. A container (ZIP today) holding a
# manifest, save points as branch folders and their assets, knowing nothing
# of the application that fills it. Built as a convenience library and linked
# statically into libSSMCore. Headers in include/, sources in src/.
AM_CXXFLAGS = $(SSM_CXX03_FLAGS)
AM_CPPFLAGS = $(DEBUG_FLAGS) -I$(srcdir)/include
AUTOMAKE_OPTIONS = subdir-objects

noinst_LTLIBRARIES = libSpumoni.la
libSpumoni_la_SOURCES = \
	include/Container.h src/Container.cpp \
	include/Folder.h src/Folder.cpp \
	include/Identity.h src/Identity.cpp \
	include/Package.h src/Package.cpp \
	include/Zip.h src/Zip.cpp
libSpumoni_la_LIBADD = $(ZLIB_LIBS)
