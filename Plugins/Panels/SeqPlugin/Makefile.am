AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/SeqPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/SeqPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = SeqPlugin_GUI.la
SeqPlugin_GUI_la_SOURCES = SeqPluginGUI.C SeqPluginGUI.h
SeqPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SeqPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/SeqPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/SeqPlugin_GUI.so"
