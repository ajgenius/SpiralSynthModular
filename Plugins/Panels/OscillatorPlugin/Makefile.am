AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/OscillatorPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/OscillatorPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = OscillatorPlugin_GUI.la
OscillatorPlugin_GUI_la_SOURCES = OscillatorPluginGUI.cpp OscillatorPluginGUI.h
OscillatorPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
OscillatorPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/OscillatorPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/OscillatorPlugin_GUI.so"
