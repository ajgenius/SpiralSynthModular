AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/SplitSwitchPlugin
plugin_LTLIBRARIES = SplitSwitchPlugin_DSP.la
SplitSwitchPlugin_DSP_la_SOURCES = SplitSwitchPlugin.h SplitSwitchPlugin.C
nodist_SplitSwitchPlugin_DSP_la_SOURCES = manifest.cpp
SplitSwitchPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SplitSwitchPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
