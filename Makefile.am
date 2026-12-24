AUTOMAKE_OPTIONS = foreign
SUBDIRS = libs/libSpumoni libs/libspiralcore GUI Plugins third-party/swh-plugins third-party/cmt third-party/blop

AM_CPPFLAGS =                                              \
                $(FLTK_CXXFLAGS)                        \
                $(SPIRALGUI_CFLAGS)           \
                $(SPIRALCORE_CFLAGS)                    \
                -I$(top_srcdir)/libs/libSpumoni/include
# The file contract: the host hands each device its own state under it.
AM_CPPFLAGS += -DSSM_INSTALLED_SCHEMA_DIR='"$(pkgdatadir)/schemas"'
AM_CPPFLAGS += -DSPIRALCORE_SCHEMA_DIR='"$(abs_top_srcdir)/libs/libspiralcore/File/schemas"'

SpiralSynthModular_LDADD = 							\
	$(FLTK_LIBS) $(MIDI_LIBS)					\
	-lm				\
	$(top_builddir)/GUI/Widgets/libSpiralWidgets.la \
	$(top_builddir)/GUI/Controls/libSpiralControls.la \
                $(top_builddir)/libs/libspiralcore/libspiralcore.la


EXTRA_DIST = autogen.sh build-aux/macos-bundle.sh GUI/SpiralSynthModular.icns Examples
EXTRA_DIST += third-party/ladspa
EXTRA_DIST += tools/native-audio/README.md tools/native-audio/build-macos.sh \
	tools/native-audio/patches/jack2-coreaudio-latency.patch \
	tools/native-audio/patches/portaudio-coreaudio-latency.patch
SpiralPlugins = $(libdir)/SpiralPlugins

.PHONY: icons
icons:
	cd GUI && $(MAKE) $(AM_MAKEFLAGS) icons

EXTRA_DIST += GUI/Art/device-controller.svg GUI/Art/spiral3d.html

dist-hook:
	for icon in "$(srcdir)"/Plugins/Devices/*/SpiralIcon.svg "$(srcdir)"/libs/libspiralcore/*/*/*Icon.svg; do \
		test -f "$$icon" || continue; \
		rel=$${icon#"$(srcdir)"/}; \
		$(MKDIR_P) "$(distdir)/$${rel%/*}" && \
		$(INSTALL_DATA) "$$icon" "$(distdir)/$$rel" || exit 1; \
	done

bin_PROGRAMS = SpiralSynthModular
nodist_SpiralSynthModular_SOURCES = SpiralSynthPluginLocation.h
SpiralSynthModular_SOURCES = MacBundle.h \
		SpiralInfo.h		\
		SpiralInfo.C		\
		SpiralSynthModular.h \
		SpiralSynthModular.C \
		SettingsWindow.h \
		SettingsWindow.C \
		UnavailablePlugin.h \
		UnavailablePlugin.C \
		main.cpp

AM_CPPFLAGS += -DSSM_EXAMPLES_DIR=\"$(pkgdatadir)/Examples\"
AM_CPPFLAGS += -DSSM_ICON_DIR='"$(pkgdatadir)/icons"'
# The host registers the built-in LADSPA device, whose header names ladspa.h.
AM_CPPFLAGS += $(LADSPA_CFLAGS)
ssm_plugindir = @PLUGINDIR@

# Widgets and loadable plugins resolve host symbols from the executable.
SpiralSynthModular_LDFLAGS = -export-dynamic

BUNDLE_DIR = $(abs_builddir)/SpiralSynthModular.app
.PHONY: bundle
if MACOS_BUNDLE
bundle: all
	+$(SHELL) "$(srcdir)/build-aux/macos-bundle.sh" "$(MAKE)" \
		"$(bindir)" "$(libdir)" "$(ssm_plugindir)" \
		"$(srcdir)" "$(PACKAGE_VERSION)" "$(BUNDLE_DIR)" "$(pkgdatadir)/schemas" "$(pkgdatadir)/icons"
else
bundle:
	@echo "Bundle packaging requires macOS"; exit 1
endif

# Example patches, including the sampler's sibling folder of waves.
install-data-local:
	(cd "$(srcdir)" && find Examples -type f -print) | \
	while IFS= read -r file; do \
		dest="$(DESTDIR)$(pkgdatadir)/$$file"; \
		$(MKDIR_P) "$${dest%/*}" && \
		$(INSTALL_DATA) "$(srcdir)/$$file" "$$dest" || exit 1; \
	done

uninstall-local:
	(cd "$(srcdir)" && find Examples -depth -print) | \
	while IFS= read -r file; do \
		dest="$(DESTDIR)$(pkgdatadir)/$$file"; \
		if test -d "$(srcdir)/$$file"; then \
			rmdir "$$dest" 2>/dev/null || :; \
		else \
			rm -f "$$dest" || exit 1; \
		fi; \
	done

if BUILD_LADSPA

# The bundled reverb the LADSPA example asks for, played and listened to.
endif
