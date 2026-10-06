AM_CPPFLAGS = -I$(top_srcdir)/libspiralcore/include -I$(top_builddir)

plugindir = @PLUGINDIR@/audio/CoreAudio
plugin_LTLIBRARIES = CoreAudio_Audio.la
CoreAudio_Audio_la_SOURCES = CoreAudioClient.h CoreAudioClient.cpp
CoreAudio_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
CoreAudio_Audio_la_LIBADD = $(top_builddir)/libspiralcore/libspiralcore.la $(CORE_AUDIO_LIBS)

install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/CoreAudio_Audio.la"

uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/CoreAudio_Audio.so"
