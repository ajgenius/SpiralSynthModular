AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/SVFilterPlugin
plugin_LTLIBRARIES = SVFilterPlugin_DSP.la
SVFilterPlugin_DSP_la_SOURCES = SVFilterPlugin.h SVFilterPlugin.C
nodist_SVFilterPlugin_DSP_la_SOURCES = manifest.cpp
SVFilterPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SVFilterPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
