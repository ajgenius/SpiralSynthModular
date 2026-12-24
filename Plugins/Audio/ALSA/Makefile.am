AUTOMAKE_OPTIONS = subdir-objects
AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir) $(ALSA_CFLAGS)
plugindir = @PLUGINDIR@/audio/ALSA
plugin_LTLIBRARIES = ALSA_Audio.la
ALSA_Audio_la_SOURCES = AlsaClient.h AlsaClient.cpp Module.cpp AlsaAtomicClock.cpp AlsaAtomicClock.h
ALSA_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
ALSA_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(ALSA_LIBS)

install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/ALSA_Audio.la"

uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/ALSA_Audio.so"
