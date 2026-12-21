#!/usr/bin/env python3
"""Upload the built website (Website/site/) to the web host, hcp65.co.za, over FTPS (FTP with TLS) with lftp.

    upload.py              make public_html on the host match site/: upload what changed, delete what is gone
    upload.py --dry-run    list what it would upload and delete, changing nothing

Build the site first (web.py build).  lftp's mirror sends a file whose size or date differs from the host's copy;
a build rewrites every file, so after one it sends them all.  --delete removes files on the host that site/ no longer
has, except those EXCLUDES names: the host's own, which never came from the site.

The login is $HCP65_UPLOAD_USER, else asked for; lftp asks for the password.  Not SFTP: that needs SSH open on the
host, which stays shut.  TLS is forced for the login and the data, and the certificate is checked.  The host's
certificate is xneelo's shared one, for *.cpt1.host-h.net, so lftp connects by the server's own name (HOST), not by
hcp65.co.za.  If xneelo moves the site to another server, find its name with: getent hosts $(getent ahostsv4 hcp65.co.za)
Install lftp with: sudo apt install lftp
"""
import argparse
import os
import shutil
import subprocess
import sys

SITE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Website', 'site')
# The server hcp65.co.za lives on, named as its TLS certificate names it.
HOST = 'ftp://www20.cpt1.host-h.net'
# FTP over TLS only: never send the password or files in the clear, and check the certificate.
TLS = ['set ftp:ssl-force true', 'set ftp:ssl-protect-data true', 'set ftp:ssl-protect-list true', 'set ssl:verify-certificate true']
REMOTE = 'public_html'
# Files on the host that aren't the site's: kept, never deleted.
EXCLUDES = ['.htaccess', 'cgi-bin/', '.well-known/']


def main():
    parser = argparse.ArgumentParser(description='Upload Website/site/ to the web host.')
    parser.add_argument('--dry-run', action='store_true', help='list what would be uploaded and deleted, changing nothing')
    arguments = parser.parse_args()

    if not shutil.which('lftp'):
        print('lftp is not installed: sudo apt install lftp', file=sys.stderr)
        return 1
    if not os.path.isfile(os.path.join(SITE, 'index.html')):
        print('%s has no index.html: build the site first (web.py build)' % SITE, file=sys.stderr)
        return 1

    user = os.environ.get('HCP65_UPLOAD_USER') or input('User for %s: ' % HOST).strip()
    if not user:
        return 1

    mirror = ['mirror', '--reverse', '--delete', '--verbose', '--parallel=4']
    if arguments.dry_run:
        mirror.append('--dry-run')
    for exclude in EXCLUDES:
        mirror += ['--exclude-glob', exclude]
    mirror += ['"%s"' % SITE, REMOTE]
    try:
        return subprocess.run(['lftp', '-u', user, '-e', '; '.join(TLS + [' '.join(mirror), 'quit']), HOST]).returncode
    except KeyboardInterrupt:
        return 130


if __name__ == '__main__':
    sys.exit(main())
