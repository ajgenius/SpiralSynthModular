AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/MasherPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/MasherPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = MasherPlugin_GUI.la
MasherPlugin_GUI_la_SOURCES = MasherPluginGUI.cpp MasherPluginGUI.h
MasherPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
MasherPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/MasherPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/MasherPlugin_GUI.so"
