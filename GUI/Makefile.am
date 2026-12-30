SUBDIRS=Widgets Panels

EXTRA_DIST = \
	options.xpm	\
	SSM.xpm \
	SpiralIcon.xpm \
	load.xpm \
	save.xpm \
	new.xpm \
	options.xpm \
	comment.xpm

EXTRA_DIST += Art/CollapsedIcons.inc Art/spiral-base.svg Art/gear-base.svg Art/spiral.svg \
	Art/render-icons.sh Art/icon.awk Art/icon.xsl Art/icons

.PHONY: icons
if HAVE_ICON_TOOLS
icons:
	XSLTPROC='$(XSLTPROC)' RSVG_CONVERT='$(RSVG_CONVERT)' MAGICK='$(MAGICK)' \
		$(SHELL) $(srcdir)/Art/render-icons.sh
else
icons:
	@echo "make icons needs xsltproc, rsvg-convert and ImageMagick, which configure did not find" >&2; exit 1
endif

icondir = $(pkgdatadir)/icons/hicolor

# Each device's drawing and its icon's name: the plugin folder's, or
# <Name>Plugin for a device built into libspiralcore.
device_icons = (cd "$(top_srcdir)" && find Plugins/Devices Plugins/Panels libs/libspiralcore -name '*Icon.svg' -print) | \
	sed -e 's|^Plugins/Panels/\([^/]*\)Icon\.svg$$|& \1|' \
		-e 's|.*/\([^/]*\)/SpiralIcon\.svg$$|& \1|' -e 's|.*/\([^/]*\)Icon\.svg$$|& \1Plugin|'

install-data-local:
	$(MKDIR_P) "$(DESTDIR)$(icondir)/scalable/devices"
	$(device_icons) | while read -r icon name; do \
		dest="$(DESTDIR)$(icondir)/scalable/devices/$$name.svg"; \
		$(AWK) -f "$(srcdir)/Art/icon.awk" "$(top_srcdir)/$$icon" > "$$dest" && \
		chmod 644 "$$dest" || exit 1; \
		for size in 36x36 44x44; do \
			$(MKDIR_P) "$(DESTDIR)$(icondir)/$$size/devices" && \
			$(INSTALL_DATA) "$(srcdir)/Art/icons/$$size/devices/$$name.png" \
				"$(DESTDIR)$(icondir)/$$size/devices/$$name.png" || exit 1; \
		done; \
	done

uninstall-local:
	$(device_icons) | while read -r icon name; do \
		rm -f "$(DESTDIR)$(icondir)/scalable/devices/$$name.svg" \
			"$(DESTDIR)$(icondir)/36x36/devices/$$name.png" \
			"$(DESTDIR)$(icondir)/44x44/devices/$$name.png" || exit 1; \
	done
