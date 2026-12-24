# Prints an icon with the base shape its <use> names (a file of its own) drawn
# straight into it. Many readers, FLTK's among them, skip <use> and nested <svg>.
/<use [^>]*\.svg#base"/ {
	base = $0
	sub(/.*<use href="/, "", base)
	sub(/#base".*/, "", base)
	folder = FILENAME
	sub(/[^\/]*$/, "", folder)
	while ((status = (getline line < (folder base))) > 0) {
		if (line ~ /^<svg /) {
			sub(/.*viewBox="/, "", line)
			sub(/".*/, "", line)
			split(line, view, " ")
			line = sprintf("<g transform=\"scale(%.8g) translate(%g %g)\">", 36 / view[3], -view[1], -view[2])
		}
		sub(/^<\/svg>/, "</g>", line)
		if (line !~ /^<(title|desc)>/)
			print line
	}
	if (status == 0)
		drawn = 1
	next
}
{ print }
END {
	if (!drawn) {
		print "icon.awk: no base shape for " FILENAME > "/dev/stderr"
		exit 1
	}
}
