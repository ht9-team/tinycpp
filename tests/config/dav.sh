#!/bin/bash
set -euo pipefail
root=$PWD
bin=$PWD/build/config/tcpp-config
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
export TCPP_DAV_USER=fixture
export TCPP_DAV_PASSWORD="$(openssl rand -hex 18)"
openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj /CN=localhost \
    -addext 'subjectAltName=DNS:localhost' -keyout server.key -out ca.pem 2>/dev/null
sudo install -m 600 server.key /etc/apache2/tcpp.key
sudo cp ca.pem /etc/apache2/tcpp.pem
printf '%s\n' "$TCPP_DAV_PASSWORD" | sudo htpasswd -ci /etc/apache2/test-users fixture
sudo a2enmod ssl dav dav_fs
sudo a2dissite 000-default || true
# Bind this disposable runner only on the private test port.
echo "Listen 127.0.0.1:9443" | sudo tee /etc/apache2/ports.conf >/dev/null
sudo install -d -o www-data -g www-data /var/lib/tcpp-dav
sudo tee /etc/apache2/sites-enabled/tcpp.conf >/dev/null <<'CONF'
<VirtualHost 127.0.0.1:9443>
    ServerName localhost
    SSLEngine on
    SSLCertificateFile /etc/apache2/tcpp.pem
    SSLCertificateKeyFile /etc/apache2/tcpp.key
    DocumentRoot /var/lib/tcpp-dav
    <Directory /var/lib/tcpp-dav>
        Dav On
        FileETag INode MTime Size
        AuthType Basic
        AuthName TinyCPP
        AuthUserFile /etc/apache2/test-users
        Require valid-user
    </Directory>
</VirtualHost>
CONF
sudo apachectl configtest
sudo systemctl restart apache2 || { sudo journalctl -u apache2 -n 25; sudo tail -20 /var/log/apache2/error.log; exit 1; }
trap 'sudo find /var/lib/tcpp-dav -type f -printf "%f %s bytes\n"; sudo tail -12 /var/log/apache2/error.log' ERR
url=https://localhost:9443/settings.json
"$bin" a --theme ocean
if "$bin" a --push "$url"; then exit 1; fi
export TCPP_DAV_CA="$tmp/ca.pem"
trap 'curl -sS --cacert "$TCPP_DAV_CA" -u "fixture:$TCPP_DAV_PASSWORD" -D - "$url" | grep -iE "^(HTTP/|ETag:|Content-Length:)" || true' ERR
"$bin" a --push "$url"
"$bin" b --pull "$url"
cmp a b
"$bin" a --theme forest
"$bin" a --push "$url"
"$bin" b --theme coral
cp b before
rc=0
"$bin" b --push "$url" || rc=$?
test "$rc" = 3
cmp a b.remote
cmp b before
"$bin" b --pull "$url"
cmp a b
sudo systemctl stop apache2
"$bin" b --color on
cp b offline
if "$bin" b --push "$url"; then exit 1; fi
cmp b offline
sudo systemctl start apache2
"$bin" b --push "$url"
"$bin" a --pull "$url"
cmp a b
if grep -Fq "$TCPP_DAV_PASSWORD" a b a.dav b.dav b.remote; then exit 1; fi
echo 'Apache WebDAV HTTPS, conflict, offline recovery and credential exclusion OK'
python3 "$root/tests/config/concurrency.py" "$bin"
