AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/DiskWriterPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/DiskWriterPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = DiskWriterPlugin_GUI.la
DiskWriterPlugin_GUI_la_SOURCES = DiskWriterPluginGUI.cpp DiskWriterPluginGUI.h
DiskWriterPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
DiskWriterPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/DiskWriterPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/DiskWriterPlugin_GUI.so"
