AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir)

plugindir = @PLUGINDIR@/audio/CoreAudio
plugin_LTLIBRARIES = CoreAudio_Audio.la
CoreAudio_Audio_la_SOURCES = CoreAudioClient.h CoreAudioClient.cpp
CoreAudio_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
CoreAudio_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(CORE_AUDIO_LIBS)

include $(top_srcdir)/Plugins/module.am
