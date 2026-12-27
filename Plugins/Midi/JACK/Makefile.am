AM_CPPFLAGS = $(SPIRALCORE_CFLAGS) -I$(top_builddir) $(JACK_MIDI_CFLAGS)

plugindir = @PLUGINDIR@/midi/JACK
plugin_LTLIBRARIES = JACK_Midi.la
JACK_Midi_la_SOURCES = JackMidiBackend.cpp
JACK_Midi_la_LDFLAGS = -module -avoid-version -shared -no-undefined
JACK_Midi_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(JACK_MIDI_LIBS) -lpthread

# The transport against a stubbed libjack: no server needed.

include $(top_srcdir)/Plugins/module.am
