AM_CPPFLAGS = $(FLTK_CXXFLAGS) -I$(top_srcdir)/GUI/Controls $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/JoystickPlugin
plugin_LTLIBRARIES = JoystickPlugin_DSP.la
JoystickPlugin_DSP_la_SOURCES = JoystickPlugin.h JoystickPlugin.C
dist_plugin_DATA = info.json
JoystickPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
JoystickPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/JoystickPlugin_DSP.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/JoystickPlugin_DSP.so"
