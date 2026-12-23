AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/MixSwitchPlugin
plugin_LTLIBRARIES = MixSwitchPlugin_DSP.la
MixSwitchPlugin_DSP_la_SOURCES = MixSwitchPlugin.h MixSwitchPlugin.C
nodist_MixSwitchPlugin_DSP_la_SOURCES = manifest.cpp
MixSwitchPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
MixSwitchPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
