AUTOMAKE_OPTIONS = foreign subdir-objects
AM_CPPFLAGS = -I$(top_builddir) -I$(srcdir)/include -I$(srcdir)/File/include -I$(srcdir)/Plugin/include -I$(srcdir)/Audio/include -I$(srcdir)/Midi/include
lib_LTLIBRARIES = libspiralcore.la
libspiralcore_la_SOURCES = \
    include/Allocator.h \
    include/Finite.h \
    include/ChannelHandler.h \
    Midi/include/Midi.h \
    include/NoteTable.h \
    include/Sample.h \
    include/Types.h \
    include/NETypes.h \
    src/Allocator.cpp \
    src/ChannelHandler.cpp \
    Midi/src/Midi.cpp \
    src/Sample.cpp \
    include/RiffWav.h \
    src/RiffWav.cpp \
    include/GraphSort.h \
    src/GraphSort.cpp
libspiralcore_la_LDFLAGS = -shared -no-undefined -version-info 2:0:0 \
	$(SPUMONI_WHOLE_ARCHIVE)
libspiralcore_la_DEPENDENCIES = $(top_builddir)/libs/libSpumoni/libSpumoni.a
# libSpumoni.a is linked in full. Nothing in the loader calls it yet.
libspiralcore_la_LIBADD = $(SFLIBS) $(JACK_LIBS) -lm \
	$(ZLIB_LIBS)

EXTRA_DIST = \
    COPYING \
    include/AsyncSampleLoader.h \
    include/Event.h \
    include/EventQueue.h \
    include/SpiralTime.h \
    src/AsyncSampleLoader.cpp \
    src/Event.cpp \
    src/EventQueue.cpp \
    src/Time.cpp

EXTRA_DIST += Audio/AUDIO-TRANSPORT.md

libspiralcore_la_SOURCES += Audio/include/AudioClient.h

libspiralcore_la_SOURCES += Plugin/include/PluginManager.h Plugin/src/PluginManager.cpp
libspiralcore_la_SOURCES += Plugin/include/DeviceClassRegistry.h Plugin/src/DeviceClassRegistry.cpp Plugin/include/EditorClassRegistry.h Plugin/src/EditorClassRegistry.cpp
libspiralcore_la_SOURCES += Plugin/include/SpiralPlugin.h Plugin/src/SpiralPlugin.cpp Audio/include/OutputAudioClient.h Audio/src/OutputAudioClient.cpp Audio/include/AudioTransportHub.h Audio/src/AudioTransportHub.cpp Plugin/include/OutputPlugin.h Plugin/src/OutputPlugin.cpp Plugin/include/OutputIcon.xpm
libspiralcore_la_SOURCES += Plugin/include/BackendModule.h Audio/include/AudioBackend.h Audio/src/AudioBackend.cpp Audio/src/AudioBackends.cpp Audio/include/DummyClient.h Audio/src/DummyClient.cpp
libspiralcore_la_SOURCES += Midi/include/MidiBackend.h Midi/src/MidiBackend.cpp Midi/include/NativeMidi.h Midi/src/NativeMidi.cpp include/ThreadCompatibility.h include/Compatibility.h
# The plugin manifest the host reads before opening a module. Its JSON
# reader stays in JSON/, which is its own library and not spiral's.

libspiralcore_la_SOURCES += src/RingBuffer.cpp include/RingBuffer.h src/CommandRingBuffer.cpp include/CommandRingBuffer.h

# The description: a device's state as positional tokens, the form the
# files have always been written in.
libspiralcore_la_SOURCES += File/include/Description.h File/src/Description.cpp

# The positional contract and its reader. The contract is data; the reader
# needs the YAJL JSON parser from ../JSON to load it.
EXTRA_DIST += \
    File/schemas/SpiralPositionalText-0.2.x.json \
    File/schemas/SpiralPositionalText-0.2.x.AUTHORS \
    File/schemas/SpiralPositionalText.history.json
if HAVE_YAJL
AM_CPPFLAGS += -I$(top_srcdir)/JSON $(YAJL_CFLAGS) -DSPIRALCORE_SCHEMA_DIR='"$(abs_srcdir)/File/schemas"'
libspiralcore_la_SOURCES += File/include/PositionalReader.h File/src/PositionalReader.cpp ../JSON/JSONParser.cpp
libspiralcore_la_SOURCES += File/src/DescriptionJSON.cpp
libspiralcore_la_LIBADD += $(YAJL_LIBS)
noinst_PROGRAMS = positional-tokens
positional_tokens_SOURCES = File/tools/positional-tokens.cpp
positional_tokens_LDADD = libspiralcore.la
endif

libspiralcore_la_SOURCES += Audio/include/AtomicClock.h
if ATOMIC_CLOCK_MACH
libspiralcore_la_SOURCES += Audio/src/MachAtomicClock.cpp
endif
EXTRA_DIST += Audio/src/MachAtomicClock.cpp

if HAVE_JACK_CLIENT
libspiralcore_la_SOURCES += Audio/src/JackClient.cpp Audio/include/JackClient.h
endif

libspiralcore_la_SOURCES += Audio/include/AudioTiming.h Audio/src/AudioTiming.cpp Audio/include/TimedAudioBuffer.h Audio/src/TimedAudioBuffer.cpp

libspiralcore_la_SOURCES += Audio/include/AudioStream.h Audio/src/AudioStream.cpp Audio/include/PresentationClock.h Audio/src/PresentationClock.cpp

libspiralcore_la_SOURCES += Audio/include/AudioTimeline.h Audio/src/AudioTimeline.cpp
