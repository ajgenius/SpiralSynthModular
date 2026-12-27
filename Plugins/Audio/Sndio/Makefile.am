AUTOMAKE_OPTIONS = subdir-objects
AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir)
plugindir = @PLUGINDIR@/audio/Sndio
plugin_LTLIBRARIES = Sndio_Audio.la
Sndio_Audio_la_SOURCES = SndioClient.h SndioClient.cpp Module.cpp
Sndio_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
Sndio_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(SNDIO_LIBS)

install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/Sndio_Audio.la"
