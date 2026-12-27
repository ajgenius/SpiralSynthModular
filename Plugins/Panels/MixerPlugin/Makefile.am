AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/MixerPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/MixerPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = MixerPlugin_GUI.la
MixerPlugin_GUI_la_SOURCES = MixerPluginGUI.cpp MixerPluginGUI.h
MixerPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
MixerPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/MixerPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/MixerPlugin_GUI.so"
