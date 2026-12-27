AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/MatrixPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = MatrixPlugin_DSP.la
MatrixPlugin_DSP_la_SOURCES = MatrixPlugin.h MatrixPlugin.C
MatrixPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
MatrixPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/module.am
