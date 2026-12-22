SUBDIRS=Controls Widgets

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
	Art/render-icons.sh Art/icon.xsl Art/README.md

.PHONY: icons
if HAVE_ICON_TOOLS
icons:
	XSLTPROC='$(XSLTPROC)' RSVG_CONVERT='$(RSVG_CONVERT)' MAGICK='$(MAGICK)' \
		$(SHELL) $(srcdir)/Art/render-icons.sh
else
icons:
	@echo "make icons needs xsltproc, rsvg-convert and ImageMagick, which configure did not find" >&2; exit 1
endif
