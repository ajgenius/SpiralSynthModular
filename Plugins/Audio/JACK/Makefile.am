AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir)

plugindir = @PLUGINDIR@/audio/JACK
plugin_LTLIBRARIES = JACK_Audio.la
JACK_Audio_la_SOURCES = JackAtomicClock.h JackAtomicClock.cpp JackClient.h JackClient.cpp JackModule.cpp
JACK_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
JACK_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(JACK_LIBS) -lpthread


install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/JACK_Audio.la"

uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/JACK_Audio.so"
