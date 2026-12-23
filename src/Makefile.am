AM_CPPFLAGS = -I$(top_srcdir)                                              \
                $(FLTK_CXXFLAGS)                        \
                $(SPIRALGUI_CFLAGS)           \
                $(SPIRALCORE_CFLAGS)                    \
                $(SPIRALPANELS_CFLAGS)                  \
                -I$(top_srcdir)/libs/libSpumoni/include
# The host registers the built-in LADSPA device, whose header names ladspa.h.
AM_CPPFLAGS += $(LADSPA_CFLAGS)

bin_PROGRAMS = SpiralSynthModular
nodist_SpiralSynthModular_SOURCES = SpiralSynthPluginLocation.h
SpiralSynthModular_SOURCES = SpiralSynthModular.h \
		SpiralSynthModular.C \
		SettingsWindow.h \
		SettingsWindow.C \
		UnavailablePlugin.h \
		UnavailablePlugin.C \
		main.cpp

SpiralSynthModular_LDADD = 							\
	$(FLTK_LIBS) $(MIDI_LIBS)					\
	-lm				\
	$(top_builddir)/GUI/Panels/libSpiralPanelWindow.la \
	$(top_builddir)/libs/libSpiralPanels/toolkits/fltk/libSpiralPanelsFltk.la \
	$(top_builddir)/GUI/Widgets/libSpiralWidgets.la \
	$(top_builddir)/GUI/Controls/libSpiralControls.la \
                $(top_builddir)/libs/libspiralcore/libspiralcore.la
