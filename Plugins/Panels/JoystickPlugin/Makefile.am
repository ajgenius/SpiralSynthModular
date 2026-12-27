AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/JoystickPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/JoystickPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = JoystickPlugin_GUI.la
JoystickPlugin_GUI_la_SOURCES = JoystickPluginGUI.C
JoystickPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
JoystickPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/JoystickPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/JoystickPlugin_GUI.so"
