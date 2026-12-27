AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/MidiPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/MidiPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = MidiPlugin_GUI.la
MidiPlugin_GUI_la_SOURCES = MidiPluginGUI.cpp MidiPluginGUI.h
MidiPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
MidiPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/MidiPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/MidiPlugin_GUI.so"
