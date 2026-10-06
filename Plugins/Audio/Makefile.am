AUTOMAKE_OPTIONS = subdir-objects
SUBDIRS =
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
DIST_SUBDIRS = PortAudio CoreAudio ALSA OSS

AM_CPPFLAGS = -I$(top_srcdir)/libspiralcore/include
