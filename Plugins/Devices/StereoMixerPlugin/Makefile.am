AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/StereoMixerPlugin
plugin_LTLIBRARIES = StereoMixerPlugin_DSP.la
StereoMixerPlugin_DSP_la_SOURCES = StereoMixerPlugin.h StereoMixerPlugin.C
nodist_StereoMixerPlugin_DSP_la_SOURCES = manifest.cpp
StereoMixerPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
StereoMixerPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
