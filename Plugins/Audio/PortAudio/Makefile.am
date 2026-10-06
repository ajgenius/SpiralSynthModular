AM_CPPFLAGS = -I$(top_srcdir)/libspiralcore/include -I$(top_builddir) $(PORTAUDIO_CFLAGS)

plugindir = @PLUGINDIR@/audio/PortAudio
plugin_LTLIBRARIES = PortAudio_Audio.la
PortAudio_Audio_la_SOURCES = PortAudioClient.h PortAudioClient.cpp
PortAudio_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
PortAudio_Audio_la_LIBADD = $(top_builddir)/libspiralcore/libspiralcore.la $(PORTAUDIO_LIBS)

install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/PortAudio_Audio.la"

uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/PortAudio_Audio.so"
