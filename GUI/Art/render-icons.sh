#!/bin/sh
set -eu

art=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$art/../.." && pwd)
core=$root/libs/libspiralcore

xsltproc=${XSLTPROC:-xsltproc}
rsvg=${RSVG_CONVERT:-rsvg-convert}
im=${MAGICK:-$(command -v magick || command -v convert || echo magick)}
for tool in "$xsltproc" "$rsvg" "$im" gzip od awk; do
	command -v "$tool" > /dev/null || { echo "render-icons: $tool not found" >&2; exit 1; }
done

tmp=$(mktemp -d "${TMPDIR:-/tmp}/render-icons.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

idof() {
	sed -n 's/.*"id"[^0-9]*\([0-9][0-9]*\).*/\1/p' "$1/info.json" 2>/dev/null | head -n 1
}
{
	for icon in "$root"/Plugins/Devices/*/SpiralIcon.svg; do
		[ -f "$icon" ] || continue
		dir=$(dirname "$icon")
		name=$(basename "$dir")
		id=$(idof "$dir")
		echo "${id:-?} ${name%Plugin} $icon"
	done
	find "$core" -name '*Icon.svg' | sort | while read -r icon; do
		name=$(basename "$icon" Icon.svg)
		case $name in
			Output) id=0 ;;
			LADSPA) id=22 ;;
			EventInput) id=289 ;;
			*) id=$(idof "$(dirname "$icon")") ;;
		esac
		echo "${id:-?} $name $icon"
	done
} > "$tmp/icons"
bad=$(awk '$1 == "?" { print $2 }' "$tmp/icons")
[ -z "$bad" ] || { echo "render-icons: no device id for $bad" >&2; exit 1; }
dup=$(awk '{ print $1 }' "$tmp/icons" | sort | uniq -d)
[ -z "$dup" ] || { echo "render-icons: duplicate device id $dup" >&2; exit 1; }

pixels() {
	"$xsltproc" --stringparam size "$2" "$art/icon.xsl" "$1" > "$tmp/icon.svg" < /dev/null
	"$rsvg" -o "$tmp/icon.png" "$tmp/icon.svg" < /dev/null
	"$im" "$tmp/icon.png" -alpha set -depth 8 "rgba:$tmp/icon.rgba" < /dev/null
	size=$(wc -c < "$tmp/icon.rgba")
	[ "$size" -eq $(($2 * $2 * 4)) ] || { echo "render-icons: $1 is not $2 px" >&2; exit 1; }
}

xpm() {
	od -An -v -tu1 | awk '
	BEGIN { alphabet = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
		keys["None"] = "  "; order[0] = "None"; n = 1 }
	{ for (i = 1; i <= NF; i++) byte[count++] = $i }
	END {
		for (p = 0; p < count; p += 4) {
			a = byte[p + 3]
			color = "None"
			if (a) {
				color = "#"
				for (c = 0; c < 3; c++)
					color = color sprintf("%02X", int((byte[p + c] * a + 181 * (255 - a) + 127) / 255))
			}
			if (!(color in keys)) {
				first = int((n - 1) / 62); second = (n - 1) % 62
				keys[color] = substr(alphabet, first + 1, 1) substr(alphabet, second + 1, 1)
				order[n++] = color
			}
			raster[p / 4] = keys[color]
		}
		print "/* XPM */"
		print "static const char * SpiralIcon_xpm[] = {"
		printf "\"36 36 %d 2\",\n", n
		for (i = 0; i < n; i++)
			printf "\"%s c %s\",\n", keys[order[i]], order[i]
		for (y = 0; y < 36; y++) {
			row = ""
			for (x = 0; x < 36; x++)
				row = row raster[y * 36 + x]
			printf "\"%s\"%s\n", row, (y < 35 ? "," : "};")
		}
	}'
}

: > "$tmp/collapsed.rgba"
mkdir -p "$art/icons/36x36/devices" "$art/icons/44x44/devices"
while read -r id name icon; do
	pixels "$icon" 44
	cat "$tmp/icon.rgba" >> "$tmp/collapsed.rgba"
	cp "$tmp/icon.png" "$art/icons/44x44/devices/${name}Plugin.png"
	pixels "$icon" 36
	cp "$tmp/icon.png" "$art/icons/36x36/devices/${name}Plugin.png"
	xpm < "$tmp/icon.rgba" > "${icon%.svg}.xpm"
done < "$tmp/icons"

for icon in "$root"/Plugins/Panels/*Icon.svg; do
	[ -f "$icon" ] || continue
	name=$(basename "$icon" Icon.svg)
	for px in 44 36; do
		pixels "$icon" $px
		cp "$tmp/icon.png" "$art/icons/${px}x$px/devices/$name.png"
	done
done

{
	echo "// Generated from the device icons' SVGs by GUI/Art/render-icons.sh"
	echo "static const int iconIDs[] = {"
	awk '{ printf "    %d, // %s\n", $1, $2 }' "$tmp/icons"
	echo "};"
	echo "static const unsigned char iconData[] = {"
	gzip -9 -n < "$tmp/collapsed.rgba" | od -An -v -tu1 |
		awk '{ for (i = 1; i <= NF; i++) { line = line $i ","; if (++k == 20) { print "    " line; line = ""; k = 0 } } }
		     END { if (k) print "    " line }'
	echo "};"
} > "$art/CollapsedIcons.inc"
echo "render-icons: $(wc -l < "$tmp/icons" | tr -d ' ') icons"
