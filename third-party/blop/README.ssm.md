# BLOP 0.2.8 - Mike Rawes

<http://deb.debian.org/debian/pool/main/b/blop/> - GPL-2.0-or-later

`blop_0.2.8.orig.tar.gz` SHA256 `7e87134fac428d2c3a44423119e273d189ef08ee35f4873d7d88d64610af3e0a`

The oscillator loader closes the directory on success and releases
libraries that lack the requested table or reject the sample rate. Only
the selected library stays loaded until the instance is destroyed.

When the active sample rate changes while the table library is resident,
BLOP reuses its samples. The new oscillator gets a private copy of the
frequency bounds and phase scale at the requested rate. Existing instances
retain their original tables.
