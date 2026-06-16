#!/usr/bin/env python3

# Copyright (C) 2026 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

import os
import base64
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization
import datetime

def _build_and_sign_cert(private_key, subject_name, issuer_name):
    """
    Sets up the mandatory fields and signs the certificate.
    """
    builder = x509.CertificateBuilder()
    builder = builder.subject_name(subject_name)
    builder = builder.issuer_name(issuer_name)
    builder = builder.public_key(private_key.public_key())

    # Note: `serial_number`, `not_valid_before`, and `not_valid_after` are strictly
    # required by the `cryptography` Python library. Removing them will cause a
    # ValueError during signing.
    builder = builder.serial_number(x509.random_serial_number())
    builder = builder.not_valid_before(datetime.datetime.now(datetime.UTC))
    builder = builder.not_valid_after(datetime.datetime.now(datetime.UTC) + datetime.timedelta(days=10))
    cert = builder.sign(private_key, hashes.SHA256())
    return cert.public_bytes(serialization.Encoding.DER)

def generate_multi_rdn_cert(private_key, cn1, cn2):
    """
    Generates a certificate where the Subject Name contains multiple Relative Distinguished
    Names (RDNs). Each RDN contains a single Common Name (CN) attribute.

    Structure:
    Subject: CN=<cn1>, CN=<cn2>
    (Internally: [ [CN=<cn1>] , [CN=<cn2>] ])
    """
    name = x509.Name([
        x509.NameAttribute(NameOID.COMMON_NAME, cn1),
        x509.NameAttribute(NameOID.COMMON_NAME, cn2),
    ])
    return _build_and_sign_cert(private_key, name, name)

def generate_single_rdn_multi_cn_cert(private_key, cn1, cn2):
    """
    Generates a certificate where the Subject Name contains a single Relative Distinguished
    Name (RDN), but that RDN is multi-valued and contains multiple Common Name (CN) attributes.

    Structure:
    Subject: CN=<cn1> + CN=<cn2>
    (Internally: [ [CN=<cn1>, CN=<cn2>] ])
    """
    rdn = x509.RelativeDistinguishedName([
        x509.NameAttribute(NameOID.COMMON_NAME, cn1),
        x509.NameAttribute(NameOID.COMMON_NAME, cn2),
    ])
    name = x509.Name([rdn])
    return _build_and_sign_cert(private_key, name, name)

def generate_single_rdn_single_cn_cert(private_key, cn):
    """
    Generates a valid certificate where the Subject Name contains a single RDN,
    which contains a single CN attribute.
    """
    name = x509.Name([
        x509.NameAttribute(NameOID.COMMON_NAME, cn),
    ])
    return _build_and_sign_cert(private_key, name, name)

def generate_certs():
    out_dir = os.path.dirname(os.path.abspath(__file__))
    private_key = ec.generate_private_key(ec.SECP256R1())

    # Encode VM names using base32hex without padding (DNSSEC compatible)
    cn1 = base64.b32hexencode(b"instance1").decode("ascii").rstrip("=").upper()
    cn2 = base64.b32hexencode(b"instance2").decode("ascii").rstrip("=").upper()

    multi_rdn_der = generate_multi_rdn_cert(private_key, cn1, cn2)
    with open(os.path.join(out_dir, "multi_rdn.der"), "wb") as f:
        f.write(multi_rdn_der)

    single_rdn_der = generate_single_rdn_multi_cn_cert(private_key, cn1, cn2)
    with open(os.path.join(out_dir, "single_rdn_multi_cn.der"), "wb") as f:
        f.write(single_rdn_der)

    single_rdn_single_cn_der = generate_single_rdn_single_cn_cert(private_key, cn1)
    with open(os.path.join(out_dir, "single_rdn_single_cn.der"), "wb") as f:
        f.write(single_rdn_single_cn_der)

if __name__ == "__main__":
    generate_certs()
