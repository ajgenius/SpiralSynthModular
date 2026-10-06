AUTOMAKE_OPTIONS = subdir-objects
SUBDIRS = ESD
DIST_SUBDIRS = ESD PipeWire PortAudio CoreAudio ALSA OSS
if HAVE_OUTPUT_PIPEWIRE
SUBDIRS += PipeWire
endif
if HAVE_OUTPUT_PORTAUDIO
SUBDIRS += PortAudio
endif
if HAVE_CORE_AUDIO_CLIENT
SUBDIRS += CoreAudio
endif
if HAVE_OUTPUT_ALSA
SUBDIRS += ALSA
endif
if HAVE_OUTPUT_OSS
SUBDIRS += OSS
endif

AM_CPPFLAGS = -I$(top_srcdir)/libspiralcore/include
