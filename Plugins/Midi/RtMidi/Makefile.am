AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir) $(RTMIDI_CFLAGS)
AM_CXXFLAGS = $(RTMIDI_CXXFLAGS)

plugindir = @PLUGINDIR@/midi/RtMidi
plugin_LTLIBRARIES = RtMidi_Midi.la
RtMidi_Midi_la_SOURCES = RtMidiBackend.cpp
RtMidi_Midi_la_LDFLAGS = -module -avoid-version -shared -no-undefined
RtMidi_Midi_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(RTMIDI_LIBS) -lpthread

include $(top_srcdir)/Plugins/module.am
