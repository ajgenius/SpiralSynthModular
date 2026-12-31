AUTOMAKE_OPTIONS = foreign subdir-objects
AM_CPPFLAGS = -I$(top_builddir) -I$(srcdir)/include -I$(srcdir)/File/include -I$(srcdir)/Data/include -I$(top_srcdir)/libs/libSpiralPanels/include -I$(srcdir)/Plugin/include -I$(srcdir)/Audio/include -I$(srcdir)/Midi/include -I$(top_srcdir)/libs/libSpumoni/include
lib_LTLIBRARIES = libspiralcore.la
libspiralcore_la_SOURCES = \
    File/include/SavedFloatText.h \
    include/Allocator.h \
    include/Finite.h \
    include/ChannelHandler.h \
    Midi/include/Midi.h \
    include/NoteSnapMask.h include/NoteTable.h \
    include/Sample.h \
    include/SignalGuard.h \
    include/Types.h \
    include/ClassicEnvelope.h \
    include/JoystickInput.h \
    include/NETypes.h \
    src/Allocator.cpp \
    src/ChannelHandler.cpp \
    Midi/src/Midi.cpp \
    src/Sample.cpp \
    include/RiffWav.h \
    src/RiffWav.cpp \
    include/AsyncSampleLoader.h \
    src/AsyncSampleLoader.cpp \
    include/SampleStream.h \
    src/SampleStream.cpp \
    include/GraphSort.h \
    src/GraphSort.cpp \
    include/EventList.h \
    src/EventList.cpp \
    include/Event.h
libspiralcore_la_LDFLAGS = -shared -no-undefined -version-info 5:0:0
# Spumoni is linked in whole as a convenience library. It has to arrive as a
# library and not as a trailing linker flag: libtool emits LDFLAGS after the
# crt epilogue, which puts the archive's .eh_frame past crtend's __FRAME_END__
# and leaves the unwinder registering a frame table it cannot parse. musl's
# loader segfaults in frame_dummy before main; glibc tolerates it silently.
libspiralcore_la_LIBADD = $(SFLIBS) -lm \
	$(top_builddir)/libs/libSpiralPanels/libSpiralPanels.la \
	$(top_builddir)/libs/libSpumoni/libSpumoni.la \
	$(ZLIB_LIBS)

libspiralcore_la_SOURCES += Data/include/PropertySource.h Data/src/PropertySource.cpp

EXTRA_DIST = \
    COPYING \
    include/EventBuffer.h \
    include/EventQueue.h \
    include/EventVoices.h \
    src/Event.cpp

libspiralcore_la_SOURCES += Audio/include/AudioClient.h

libspiralcore_la_SOURCES += Plugin/include/PluginManager.h Plugin/src/PluginManager.cpp
libspiralcore_la_SOURCES += Plugin/include/DeviceClassRegistry.h Plugin/src/DeviceClassRegistry.cpp Plugin/include/PanelRegistry.h Plugin/src/PanelRegistry.cpp Plugin/include/PanelFiles.h Plugin/src/PanelFiles.cpp
libspiralcore_la_SOURCES += Plugin/include/PluginManifest.h Plugin/src/PluginManifest.cpp Plugin/include/PassthroughPlugin.h Plugin/src/PassthroughPlugin.cpp
libspiralcore_la_SOURCES += Plugin/include/SpiralPlugin.h Plugin/src/SpiralPlugin.cpp Audio/include/OutputAudioClient.h Audio/src/OutputAudioClient.cpp Audio/include/AudioTransportHub.h Audio/src/AudioTransportHub.cpp Plugin/include/OutputPlugin.h Plugin/src/OutputPlugin.cpp Plugin/include/OutputIcon.xpm Plugin/include/EventInputPlugin.h Plugin/src/EventInputPlugin.cpp Plugin/include/EventInputIcon.xpm Plugin/include/SubPatchDevice.h Plugin/src/SubPatchDevice.cpp Plugin/include/VoicePool.h Plugin/src/VoicePool.cpp
libspiralcore_la_SOURCES += Plugin/include/PatchDescription.h
libspiralcore_la_SOURCES += Plugin/include/Device.h Plugin/src/Device.cpp
libspiralcore_la_SOURCES += Plugin/include/Property.h Plugin/src/Property.cpp
libspiralcore_la_SOURCES += Plugin/include/AudioDriver.h
if BUILD_LADSPA
# The LADSPA device (id 22) and its catalog, built in like Output.
libspiralcore_la_SOURCES += Plugin/include/LADSPAInfo.h Plugin/src/LADSPAInfo.cpp \
	Plugin/include/LADSPAPlugin.h Plugin/src/LADSPAPlugin.cpp Plugin/src/LADSPAPanel.cpp Plugin/src/LADSPASwitch.cpp
AM_CPPFLAGS += $(LADSPA_CFLAGS)
libspiralcore_la_LIBADD += $(LRDFLIBS)
else
EXTRA_DIST += Plugin/include/LADSPAInfo.h Plugin/src/LADSPAInfo.cpp \
	Plugin/include/LADSPAPlugin.h Plugin/src/LADSPAPlugin.cpp Plugin/src/LADSPAPanel.cpp Plugin/src/LADSPASwitch.cpp
endif
EXTRA_DIST += Plugin/include/LADSPAIcon.xpm
libspiralcore_la_SOURCES += Plugin/include/BackendModule.h Audio/include/AudioBackend.h Audio/include/RoutedAudioClient.h Audio/src/AudioBackend.cpp Audio/src/AudioBackends.cpp Audio/include/DummyClient.h Audio/src/DummyClient.cpp
libspiralcore_la_SOURCES += Midi/include/MidiBackend.h Midi/src/MidiBackend.cpp Midi/include/NativeMidi.h Midi/src/NativeMidi.cpp include/ThreadCompatibility.h include/SharedValue.h include/Compatibility.h
libspiralcore_la_SOURCES += Midi/include/MidiMap.h Midi/src/MidiMap.cpp

libspiralcore_la_SOURCES += include/EventClip.h src/EventClip.cpp Plugin/include/ScoreProperty.h Plugin/src/ScoreProperty.cpp
libspiralcore_la_SOURCES += src/RingBuffer.cpp include/RingBuffer.h src/CommandRingBuffer.cpp include/CommandRingBuffer.h
libspiralcore_la_SOURCES += src/SpiralFFT.c include/SpiralFFT.h include/SpiralFFTWCompat.h

# The description: a device's state as positional tokens, the form the
# files have always been written in.
libspiralcore_la_SOURCES += File/include/Description.h File/include/PropertyDescription.h File/src/Description.cpp
libspiralcore_la_SOURCES += File/include/DocumentSection.h File/include/PatchProject.h File/src/PatchProject.cpp File/src/LegacySampleFiles.cpp
libspiralcore_la_SOURCES += File/include/SearchPaths.h File/src/SearchPaths.cpp
# Where the program's files go when they are installed.
AM_CPPFLAGS += -DSSM_BIN_DIR='"$(bindir)"' -DSSM_PLUGIN_DIR='"@PLUGINDIR@"' -DSSM_SHARE_DIR='"$(pkgdatadir)"'
libspiralcore_la_SOURCES += File/include/ApplicationPaths.h File/src/ApplicationPaths.cpp
libspiralcore_la_SOURCES += File/include/License.h File/src/License.cpp File/src/LicenseTexts.inc

# The positional contract and its reader. The contract is data; Spumoni's
# JSON reader loads it.
schemadir = $(pkgdatadir)/schemas
dist_schema_DATA = \
    File/schemas/SpiralPositionalText.json \
    File/schemas/SpiralPositionalText.AUTHORS
SPIRALCORE_SCHEMA_DIR = $(abs_srcdir)/File/schemas
AM_CPPFLAGS += -DSPIRALCORE_SCHEMA_DIR='"$(SPIRALCORE_SCHEMA_DIR)"'
libspiralcore_la_SOURCES += File/include/EventMapImport.h File/src/EventMapImport.cpp File/include/PositionalReader.h \
	File/include/FileVersion.h \
	File/include/PatchFile.h File/src/PositionalReader.cpp \
	File/src/FileVersion.cpp \
	File/src/PatchFile.cpp File/src/PatchSchema.cpp
libspiralcore_la_SOURCES += File/src/DescriptionJSON.cpp
noinst_PROGRAMS = positional-tokens
positional_tokens_SOURCES = File/tools/positional-tokens.cpp
positional_tokens_LDADD = libspiralcore.la

libspiralcore_la_SOURCES += Audio/include/AtomicClock.h Audio/src/AtomicClock.cpp
if ATOMIC_CLOCK_MACH
libspiralcore_la_SOURCES += Audio/src/MachAtomicClock.cpp
endif
if ATOMIC_CLOCK_WINDOWS
libspiralcore_la_SOURCES += Audio/src/WinAtomicClock.cpp
endif
if ATOMIC_CLOCK_POSIX
libspiralcore_la_SOURCES += Audio/src/PosixAtomicClock.cpp
endif

libspiralcore_la_SOURCES += Audio/include/AudioTiming.h Audio/src/AudioTiming.cpp Audio/include/TimedAudioBuffer.h Audio/src/TimedAudioBuffer.cpp

libspiralcore_la_SOURCES += Audio/include/AudioStream.h Audio/src/AudioStream.cpp Audio/include/PresentationClock.h Audio/src/PresentationClock.cpp Audio/include/SessionClock.h Audio/src/SessionClock.cpp

libspiralcore_la_SOURCES += Audio/include/AudioTimeline.h Audio/src/AudioTimeline.cpp

libspiralcore_la_SOURCES += include/AtomicTripleBuffer.h include/SampleFeed.h src/SampleFeed.cpp

EMBED_MANIFEST = $(top_builddir)/tools/embed-manifest/embed-manifest$(EXEEXT)
AM_CPPFLAGS += -I$(srcdir)/Devices/DiskWriter
libspiralcore_la_SOURCES += Devices/DiskWriter/DiskWriterPlugin.h Devices/DiskWriter/DiskWriterPlugin.cpp Devices/DiskWriter/DiskWriterIcon.xpm
AM_CPPFLAGS += -I$(srcdir)/Devices/Midi
libspiralcore_la_SOURCES += Devices/Midi/MidiPlugin.h Devices/Midi/MidiPlugin.cpp Devices/Midi/MidiIcon.xpm
nodist_libspiralcore_la_SOURCES = Devices/DiskWriter/manifest.cpp Devices/Output/manifest.cpp Devices/Midi/manifest.cpp
CLEANFILES = Devices/DiskWriter/manifest.cpp Devices/Output/manifest.cpp Devices/Jack/manifest.cpp Devices/Midi/manifest.cpp
EXTRA_DIST += Devices/DiskWriter/info.json Devices/Output/info.json Devices/Jack/info.json Devices/Midi/info.json
if HAVE_JACK_CLIENT
AM_CPPFLAGS += -I$(srcdir)/Devices/Jack
libspiralcore_la_SOURCES += Devices/Jack/JackPlugin.h Devices/Jack/JackPlugin.cpp Devices/Jack/JackIcon.xpm
nodist_libspiralcore_la_SOURCES += Devices/Jack/manifest.cpp
else
EXTRA_DIST += Devices/Jack/JackPlugin.h Devices/Jack/JackPlugin.cpp Devices/Jack/JackIcon.xpm
endif

Devices/DiskWriter/manifest.cpp: $(srcdir)/Devices/DiskWriter/info.json $(EMBED_MANIFEST)
	$(MKDIR_P) Devices/DiskWriter
	$(EMBED_MANIFEST) $(srcdir)/Devices/DiskWriter/info.json $@ DiskWriterManifest

Devices/Jack/manifest.cpp: $(srcdir)/Devices/Jack/info.json $(EMBED_MANIFEST)
	$(MKDIR_P) Devices/Jack
	$(EMBED_MANIFEST) $(srcdir)/Devices/Jack/info.json $@ JackManifest

Devices/Midi/manifest.cpp: $(srcdir)/Devices/Midi/info.json $(EMBED_MANIFEST)
	$(MKDIR_P) Devices/Midi
	$(EMBED_MANIFEST) $(srcdir)/Devices/Midi/info.json $@ MidiManifest

Devices/Output/manifest.cpp: $(srcdir)/Devices/Output/info.json $(EMBED_MANIFEST)
	$(MKDIR_P) Devices/Output
	$(EMBED_MANIFEST) $(srcdir)/Devices/Output/info.json $@ OutputManifest

libspiralcore_la_SOURCES += Plugin/include/BoundPanel.h Plugin/src/BoundPanel.cpp
