AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/DistributorPlugin
plugin_LTLIBRARIES = DistributorPlugin_DSP.la
DistributorPlugin_DSP_la_SOURCES = DistributorPlugin.h DistributorPlugin.C
nodist_DistributorPlugin_DSP_la_SOURCES = manifest.cpp
DistributorPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
DistributorPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
