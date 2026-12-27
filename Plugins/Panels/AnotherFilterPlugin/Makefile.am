AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/AnotherFilterPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/AnotherFilterPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = AnotherFilterPlugin_GUI.la
AnotherFilterPlugin_GUI_la_SOURCES = AnotherFilterPluginGUI.cpp AnotherFilterPluginGUI.h
AnotherFilterPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
AnotherFilterPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/AnotherFilterPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/AnotherFilterPlugin_GUI.so"
