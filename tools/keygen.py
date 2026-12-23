import os
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives import serialization

os.makedirs("keys", exist_ok=True)

priv = Ed25519PrivateKey.generate()
pub = priv.public_key()

# Save private key (PEM)
with open("keys/ed25519_private.pem", "wb") as f:
    f.write(priv.private_bytes(
        encoding=serialization.Encoding.PEM,
        format=serialization.PrivateFormat.PKCS8,
        encryption_algorithm=serialization.NoEncryption()
    ))

# Export raw 32-byte public key as a C header for the bootloader
pub_bytes = pub.public_bytes(
    encoding=serialization.Encoding.Raw,
    format=serialization.PublicFormat.Raw
)

hex_lines = []
for i in range(0, 32, 8):
    chunk = ", ".join(f"0x{b:02x}" for b in pub_bytes[i:i+8])
    hex_lines.append(f"    {chunk},")

header = (
    "#ifndef PUBKEY_H\n"
    "#define PUBKEY_H\n\n"
    "#include <stdint.h>\n\n"
    "static const uint8_t BL_ED25519_PUBKEY[32] = {\n"
    + "\n".join(hex_lines) + "\n"
    "};\n\n"
    "#endif\n"
)

with open("common/pubkey.h", "w") as f:
    f.write(header)

print("Generated keys/ed25519_private.pem (KEEP PRIVATE)")
print("Generated common/pubkey.h (32-byte raw public key)")
