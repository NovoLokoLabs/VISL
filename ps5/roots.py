"""third/cacert.pem (Mozilla's root certificates, curl.se/ca) -> build/roots.c"""

import base64, re

t = open("../third/cacert.pem", encoding="utf8").read()
o = bytearray()
n = 0
for c in re.findall(r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----", t, re.S):
    d = base64.b64decode(c)
    o += len(d).to_bytes(2, "little") + d
    n += 1
o += b"\0\0"
assert n > 100, "the root certificates are not complete"
open("build/roots.c", "w").write("const unsigned char visl_roots[]={%s};\n" % ",".join(map(str, o)))
print(n, "roots", len(o) >> 10, "KB")
