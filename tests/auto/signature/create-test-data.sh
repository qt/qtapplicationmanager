#!/bin/bash
# Copyright (C) 2021 The Qt Company Ltd.
# Copyright (C) 2019 Luxoft Sweden AB
# Copyright (C) 2018 Pelagicore AG
# SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only WITH Qt-GPL-exception-1.0

echo "Recreating test data"

certdir="../../data/certificates/"

if [ ! -f $certdir/dev-certs/dev-1.p12 ]; then
  if [ -n "$BUILD_DIR" ] && [ -f "$BUILD_DIR/tests/data/certificates/dev-certs/dev-1.p12" ]; then
    certdir="$BUILD_DIR/tests/data/certificates/"
  else
    echo "Please generate test certificates in $certdir first or set"
    echo "  \$BUILD_DIR to point to your build folder."
    exit 1
  fi
fi

cp $certdir/dev-certs/dev-1.p12 signing.p12
cp $certdir/dev-certs/dev-narrow.p12 signing-narrow.p12
cp $certdir/dev-certs/dev-huge.p12 signing-huge.p12
cp $certdir/dev-certs/dev-legacy.p12 signing-legacy.p12
cp $certdir/dev-certs/dev-multiversion.p12 signing-multiversion.p12
cp $certdir/dev-certs/dev-pkgidonly.p12 signing-pkgidonly.p12
openssl pkcs12 -export -out signing-no-key.p12 -password pass:password \
               -inkey $certdir/dev-certs/dev-1-priv.key -certfile $certdir/root-ca/root-ca.crt \
               -in $certdir/dev-certs/dev-1.crt -name "Developer 1 Certificate (no key)" -nokeys
cat $certdir/root-ca/root-ca.crt $certdir/dev-ca/dev-ca.crt >verifying.crt
openssl x509 -in $certdir/dev-certs/dev-1.crt -noout -fingerprint -sha1 -dates \
             -serial -issuer -subject >dev.info
openssl x509 -in $certdir/dev-certs/dev-1.crt -noout -fingerprint -sha256 >>dev.info
openssl x509 -in $certdir/root-ca/root-ca.crt -noout -fingerprint -sha1 -dates \
             -serial -issuer -subject >root-ca.info
openssl x509 -in $certdir/root-ca/root-ca.crt -noout -fingerprint -sha256 >>root-ca.info
openssl x509 -in $certdir/dev-ca/dev-ca.crt -noout -fingerprint -sha1 -dates \
             -serial -issuer -subject >dev-ca.info
openssl x509 -in $certdir/dev-ca/dev-ca.crt -noout -fingerprint -sha256 >>dev-ca.info
openssl cms -sign -signer $certdir/dev-certs/dev-1.crt -md sha1 -binary -outform DER \
            -in <(echo "p7Hash" | base64 - | tr -d '\n') \
            -inkey $certdir/dev-certs/dev-1-priv.key -out signature-legacy-sha1.p7
openssl cms -sign -signer $certdir/dev-certs/dev-1.crt -md sha256 -binary -outform DER \
            -in <(echo "p7Hash" | base64 - | tr -d '\n') \
            -inkey $certdir/dev-certs/dev-1-priv.key -certfile $certdir/dev-ca/dev-ca.crt \
            -out signature-embedded-intermediate.p7
openssl cms -sign -signer $certdir/dev-certs/dev-1.crt -md sha256 -binary -nodetach -outform DER \
            -in <(echo "p7Hash" | base64 - | tr -d '\n') \
            -inkey $certdir/dev-certs/dev-1-priv.key -out signature-attached.p7

# ML-DSA-65 (needs OpenSSL >= 3.5 when the certificates were generated)
if [ -f $certdir/pq-dev-certs/dev-mldsa65.p12 ]; then
  cp $certdir/pq-dev-certs/dev-mldsa65.p12 signing-mldsa65.p12
  cat $certdir/pq-root-ca/pq-root-ca.crt $certdir/pq-dev-ca/pq-dev-ca.crt >verifying-mldsa65.crt
  # RFC 9882: SHA-256 is only suitable for ML-DSA-44
  openssl cms -sign -signer $certdir/pq-dev-certs/dev-mldsa65.crt -md sha512 -binary -outform DER \
              -in <(echo "p7Hash" | base64 - | tr -d '\n') \
              -inkey $certdir/pq-dev-certs/dev-mldsa65-priv.key -out signature-mldsa65-openssl.p7
else
  echo "Skipping the ML-DSA test data: no ML-DSA test certificates were generated"
fi
