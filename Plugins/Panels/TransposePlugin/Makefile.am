AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/TransposePlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/TransposePlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = TransposePlugin_GUI.la
TransposePlugin_GUI_la_SOURCES = TransposePluginGUI.cpp TransposePluginGUI.h
TransposePlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
TransposePlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/TransposePlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/TransposePlugin_GUI.so"
