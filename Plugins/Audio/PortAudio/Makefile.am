AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir) $(PORTAUDIO_CFLAGS)

plugindir = @PLUGINDIR@/audio/PortAudio
plugin_LTLIBRARIES = PortAudio_Audio.la
PortAudio_Audio_la_SOURCES = PortAudioClient.h PortAudioClient.cpp
PortAudio_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
PortAudio_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(PORTAUDIO_LIBS)

include $(top_srcdir)/Plugins/module.am
