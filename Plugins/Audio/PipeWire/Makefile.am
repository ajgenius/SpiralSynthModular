AUTOMAKE_OPTIONS = subdir-objects
AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir)
AM_CPPFLAGS += $(PIPEWIRE_CFLAGS)
plugindir = @PLUGINDIR@/audio/PipeWire
plugin_LTLIBRARIES =
plugin_LTLIBRARIES += PipeWire_Audio.la
PipeWire_Audio_la_SOURCES = PipeWireClient.C PipeWireClient.h PipeWireModule.cpp
PipeWire_Audio_la_CPPFLAGS = $(AM_CPPFLAGS)
PipeWire_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
PipeWire_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(PIPEWIRE_LIBS) -lpthread

install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/PipeWire_Audio.la"

uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/PipeWire_Audio.so"
