#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:rfka01
"""
Fetch the free fonts shipped in the fonts/ directory.

The fonts are used by layout files (font="..." attribute on <text> and
<simplecounter>).  Only fonts whose licence allows redistribution are
listed.  Files are kept unmodified: some licences (SIL OFL with a
Reserved Font Name) forbid subsetting a font under its original name.

This script is only run by maintainers when a font is added or updated.
MAME itself never downloads anything.

Usage:  python3 scripts/fonts/update.py [--check]

  --check   only verify the files already in fonts/ against the
            checksums below, do not download
"""

import hashlib
import os
import sys
import urllib.request

GOOGLE_FONTS = 'https://raw.githubusercontent.com/google/fonts/main/'

# file in fonts/ : (source URL, SHA-256)
FONTS = {
	'Carlito-Italic.ttf': (
		GOOGLE_FONTS + 'ofl/carlito/Carlito-Italic.ttf',
		'0b019225e58d702bfedcbd35c21696769f8ee115cb6343f84c2f240312450d1c'),
}

# licence file in fonts/ : source URL (no checksum, text may be reformatted upstream)
LICENSES = {
	'Carlito-OFL.txt': GOOGLE_FONTS + 'ofl/carlito/OFL.txt',
}


def sha256(path):
	h = hashlib.sha256()
	with open(path, 'rb') as f:
		for block in iter(lambda: f.read(65536), b''):
			h.update(block)
	return h.hexdigest()


def fetch(url):
	with urllib.request.urlopen(url) as r:
		return r.read()


def main(argv):
	check_only = '--check' in argv[1:]
	root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'fonts')
	root = os.path.normpath(root)
	ok = True

	for name, (url, digest) in FONTS.items():
		path = os.path.join(root, name)
		if not check_only:
			data = fetch(url)
			if hashlib.sha256(data).hexdigest() != digest:
				sys.stderr.write('%s: checksum mismatch, upstream file changed - check it and update the checksum\n' % name)
				ok = False
				continue
			with open(path, 'wb') as f:
				f.write(data)
		if not os.path.exists(path):
			sys.stderr.write('%s: missing\n' % name)
			ok = False
		elif sha256(path) != digest:
			sys.stderr.write('%s: checksum mismatch\n' % name)
			ok = False
		else:
			print('%s: ok' % name)

	for name, url in LICENSES.items():
		path = os.path.join(root, name)
		if not check_only:
			with open(path, 'wb') as f:
				f.write(fetch(url))
		if not os.path.exists(path):
			sys.stderr.write('%s: missing\n' % name)
			ok = False
		else:
			print('%s: ok' % name)

	return 0 if ok else 1


if __name__ == '__main__':
	sys.exit(main(sys.argv))
