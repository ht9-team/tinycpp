#!/bin/bash
set -euo pipefail
mkdir -p build/config build/vendor
root=$PWD
cd build/vendor
curl -fLsS --retry 3 https://github.com/curl/curl/releases/download/curl-8_24_0/curl-8.24.0.tar.xz -o curl.tar.xz
echo 'fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174  curl.tar.xz' | sha256sum -c -
tar xf curl.tar.xz
cd curl-8.24.0
CFLAGS="-Os" ./configure --disable-shared --enable-static --disable-docs --disable-manual \
  --enable-http --disable-dict --disable-file --disable-ftp --disable-gopher --disable-imap \
  --disable-ldap --disable-ldaps --disable-mqtt --disable-pop3 --disable-rtsp --disable-smb \
  --disable-smtp --disable-telnet --disable-tftp --disable-ipfs --disable-websockets \
  --without-zlib --without-brotli --without-zstd --without-libidn2 --without-libpsl \
  --without-nghttp2 --without-nghttp3 --without-ngtcp2 --without-libssh2 --without-librtmp \
  --without-gssapi --with-openssl --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt > ../configure.log
tail -45 ../configure.log
make -C lib -j3 >../build.log
cp COPYING "$root/build/config/curl-notice.txt"
cp /usr/share/doc/libssl-dev/copyright "$root/build/config/openssl-notice.txt"
cp /usr/share/common-licenses/Apache-2.0 "$root/build/config/Apache-2.0.txt"
cd "$root"
g++ -std=c++17 -Wall -Wextra -Werror -Os -s -static -I. -Ibuild/vendor/curl-8.24.0/include \
  apps/linux/config.cpp shared/sync/curl.cpp build/vendor/curl-8.24.0/lib/.libs/libcurl.a \
  -lssl -lcrypto -lpthread -ldl -o build/config/tcpp-config
file=build/config/tcpp-config
readelf -lWd "$file" > build/config-elf
if grep -Eq 'INTERP|NEEDED|RWE' build/config-elf; then exit 1; fi
if [ "$(stat -c%s "$file")" -gt 20971520 ]; then
    command -v upx || sudo apt-get install -y upx-ucl
    upx --best "$file"
    upx -t "$file"
fi
