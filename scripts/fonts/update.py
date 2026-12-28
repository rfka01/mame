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
import io
import os
import sys
import tarfile
import urllib.request

GOOGLE_FONTS = 'https://raw.githubusercontent.com/google/fonts/main/'
DEJAVU = 'https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2#dejavu-fonts-ttf-2.37/'

# file in fonts/ : (source URL, SHA-256)
# a file inside a tar archive is given as archive URL#member
FONTS = {
	'Carlito-Italic.ttf': (
		GOOGLE_FONTS + 'ofl/carlito/Carlito-Italic.ttf',
		'0b019225e58d702bfedcbd35c21696769f8ee115cb6343f84c2f240312450d1c'),
	'DejaVuSans-Regular.ttf': (
		DEJAVU + 'ttf/DejaVuSans.ttf',
		'7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954'),
}

# licence file in fonts/ : source URL (no checksum, text may be reformatted upstream)
LICENSES = {
	'Carlito-OFL.txt': GOOGLE_FONTS + 'ofl/carlito/OFL.txt',
	'DejaVuSans-LICENSE.txt': DEJAVU + 'LICENSE',
}


def sha256(path):
	h = hashlib.sha256()
	with open(path, 'rb') as f:
		for block in iter(lambda: f.read(65536), b''):
			h.update(block)
	return h.hexdigest()


def fetch(url):
	url, _, member = url.partition('#')
	with urllib.request.urlopen(url) as r:
		data = r.read()
	if member:
		with tarfile.open(fileobj=io.BytesIO(data)) as t:
			data = t.extractfile(member).read()
	return data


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
