AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/TrigPlugin
plugin_LTLIBRARIES = TrigPlugin_DSP.la
TrigPlugin_DSP_la_SOURCES = TrigPlugin.h TrigPlugin.C
nodist_TrigPlugin_DSP_la_SOURCES = manifest.cpp
TrigPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
TrigPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
