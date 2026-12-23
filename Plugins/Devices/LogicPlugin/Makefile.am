AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/LogicPlugin
plugin_LTLIBRARIES = LogicPlugin_DSP.la
LogicPlugin_DSP_la_SOURCES = LogicPlugin.h LogicPlugin.C
nodist_LogicPlugin_DSP_la_SOURCES = manifest.cpp
LogicPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
LogicPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
