AUTOMAKE_OPTIONS = foreign subdir-objects
AM_CPPFLAGS = -I$(top_builddir) -I$(srcdir)/include $(PORTAUDIO_CFLAGS) $(ALSA_CFLAGS)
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
libspiralcore_la_LIBADD = $(MIDI_LIBS) $(AMIDILIBS) $(SFLIBS) $(PORTAUDIO_LIBS) $(ALSA_LIBS) $(JACK_LIBS) $(CORE_AUDIO_LIBS) -lm

EXTRA_DIST = \
    CHANGES \
    COPYING \
    README \
    SConstruct \
    include/AsyncSampleLoader.h \
    include/Event.h \
    include/EventQueue.h \
    include/OSCServer.h \
    include/PortAudioClient.h \
    include/SearchPaths.h \
    include/SpiralTime.h \
    include/Trace.h \
    include/Tuna.h \
    src/AsyncSampleLoader.cpp \
    src/Event.cpp \
    src/EventQueue.cpp \
    src/OSCServer.cpp \
    src/PortAudioClient.cpp \
    src/SearchPaths.cpp \
    src/Time.cpp \
    src/Tuna.cpp

EXTRA_DIST += README.ssm AUDIO-TRANSPORT.md

libspiralcore_la_SOURCES += include/AudioClient.h

libspiralcore_la_SOURCES += include/PluginLoader.h src/PluginLoader.cpp
libspiralcore_la_SOURCES += include/AudioBackend.h src/AudioBackend.cpp src/AudioBackends.cpp include/DummyClient.h src/DummyClient.cpp

libspiralcore_la_SOURCES += src/RingBuffer.cpp include/RingBuffer.h src/CommandRingBuffer.cpp include/CommandRingBuffer.h

libspiralcore_la_SOURCES += include/AtomicClock.h
if ATOMIC_CLOCK_MACH
libspiralcore_la_SOURCES += src/MachAtomicClock.cpp
endif
if ATOMIC_CLOCK_ALSA
libspiralcore_la_SOURCES += src/AlsaAtomicClock.cpp include/AlsaAtomicClock.h
endif
EXTRA_DIST += src/AlsaAtomicClock.cpp include/AlsaAtomicClock.h src/MachAtomicClock.cpp
if HAVE_OUTPUT_PORTAUDIO
libspiralcore_la_SOURCES += src/PortAudioClient.cpp include/PortAudioClient.h
endif
if HAVE_OUTPUT_ALSA
libspiralcore_la_SOURCES += src/AlsaClient.cpp include/AlsaClient.h
endif
if HAVE_OUTPUT_OSS
libspiralcore_la_SOURCES += src/OSSClient.cpp include/OSSClient.h
endif

if HAVE_JACK_CLIENT
libspiralcore_la_SOURCES += src/JackClient.cpp include/JackClient.h
endif

if HAVE_CORE_AUDIO_CLIENT
libspiralcore_la_SOURCES += src/CoreAudioClient.cpp include/CoreAudioClient.h
endif

libspiralcore_la_SOURCES += include/AudioTiming.h src/AudioTiming.cpp include/TimedAudioBuffer.h src/TimedAudioBuffer.cpp

libspiralcore_la_SOURCES += include/AudioStream.h src/AudioStream.cpp include/PresentationClock.h src/PresentationClock.cpp
