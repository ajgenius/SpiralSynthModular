AM_CPPFLAGS = $(FLTK_CXXFLAGS) -I$(top_srcdir)/GUI/Controls $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/ComplexEnvelopePlugin
plugin_LTLIBRARIES = ComplexEnvelopePlugin_DSP.la
ComplexEnvelopePlugin_DSP_la_SOURCES = ComplexEnvelopePlugin.h ComplexEnvelopePlugin.C
nodist_ComplexEnvelopePlugin_DSP_la_SOURCES = manifest.cpp
ComplexEnvelopePlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
ComplexEnvelopePlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
