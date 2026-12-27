AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/BeatMatchPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/BeatMatchPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = BeatMatchPlugin_GUI.la
BeatMatchPlugin_GUI_la_SOURCES = BeatMatchPluginGUI.cpp BeatMatchPluginGUI.h
BeatMatchPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
BeatMatchPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/BeatMatchPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/BeatMatchPlugin_GUI.so"
