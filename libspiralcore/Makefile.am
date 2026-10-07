AUTOMAKE_OPTIONS = foreign subdir-objects
AM_CPPFLAGS = -I$(top_builddir) -I$(srcdir)/include
lib_LTLIBRARIES = libspiralcore.la
libspiralcore_la_SOURCES = \
    include/Allocator.h \
    include/Finite.h \
    include/ChannelHandler.h \
    include/Midi.h \
    include/NoteTable.h \
    include/Sample.h \
    include/Types.h \
    include/NETypes.h \
    src/Allocator.cpp \
    src/ChannelHandler.cpp \
    src/Midi.cpp \
    src/Sample.cpp \
    include/RiffWav.h \
    src/RiffWav.cpp
libspiralcore_la_LDFLAGS = -shared -no-undefined -version-info 2:0:0
libspiralcore_la_LIBADD = $(SFLIBS) $(JACK_LIBS) -lm

EXTRA_DIST = \
    CHANGES \
    COPYING \
    README \
    SConstruct \
    include/AsyncSampleLoader.h \
    include/Event.h \
    include/EventQueue.h \
    include/OSCServer.h \
    include/SearchPaths.h \
    include/SpiralTime.h \
    include/Trace.h \
    include/Tuna.h \
    src/AsyncSampleLoader.cpp \
    src/Event.cpp \
    src/EventQueue.cpp \
    src/OSCServer.cpp \
    src/SearchPaths.cpp \
    src/Time.cpp \
    src/Tuna.cpp

EXTRA_DIST += README.ssm AUDIO-TRANSPORT.md

libspiralcore_la_SOURCES += include/AudioClient.h

libspiralcore_la_SOURCES += include/PluginManager.h src/PluginManager.cpp
libspiralcore_la_SOURCES += include/DeviceClassRegistry.h src/DeviceClassRegistry.cpp include/EditorClassRegistry.h src/EditorClassRegistry.cpp
libspiralcore_la_SOURCES += include/SpiralPlugin.h src/SpiralPlugin.cpp include/OutputAudioClient.h src/OutputAudioClient.cpp include/AudioTransportHub.h src/AudioTransportHub.cpp include/OutputPlugin.h src/OutputPlugin.cpp include/OutputIcon.xpm
libspiralcore_la_SOURCES += include/BackendModule.h include/AudioBackend.h src/AudioBackend.cpp src/AudioBackends.cpp include/DummyClient.h src/DummyClient.cpp
libspiralcore_la_SOURCES += include/MidiBackend.h src/MidiBackend.cpp include/NativeMidi.h src/NativeMidi.cpp include/ThreadCompatibility.h include/Compatibility.h

libspiralcore_la_SOURCES += src/RingBuffer.cpp include/RingBuffer.h src/CommandRingBuffer.cpp include/CommandRingBuffer.h

libspiralcore_la_SOURCES += include/AtomicClock.h
if ATOMIC_CLOCK_MACH
libspiralcore_la_SOURCES += src/MachAtomicClock.cpp
endif
EXTRA_DIST += src/MachAtomicClock.cpp

if HAVE_JACK_CLIENT
libspiralcore_la_SOURCES += src/JackClient.cpp include/JackClient.h
endif

libspiralcore_la_SOURCES += include/AudioTiming.h src/AudioTiming.cpp include/TimedAudioBuffer.h src/TimedAudioBuffer.cpp

libspiralcore_la_SOURCES += include/AudioStream.h src/AudioStream.cpp include/PresentationClock.h src/PresentationClock.cpp

libspiralcore_la_SOURCES += include/AudioTimeline.h src/AudioTimeline.cpp
