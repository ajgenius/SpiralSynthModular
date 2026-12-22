AUTOMAKE_OPTIONS = foreign subdir-objects
AM_CPPFLAGS = -I$(srcdir)/include -I$(srcdir)/src -I$(top_srcdir)/libs/libSpumoni/include
AM_CXXFLAGS = -fPIC

noinst_LTLIBRARIES = libSpiralPanels.la
libSpiralPanels_la_SOURCES = \
	include/DataSource.h src/DataSource.cpp \
	include/Binding.h src/Binding.cpp \
	include/MemorySource.h src/MemorySource.cpp \
	include/RowSource.h src/RowSource.cpp \
	include/ValueRule.h src/ValueRule.cpp \
	include/Handlers.h src/Handlers.cpp
