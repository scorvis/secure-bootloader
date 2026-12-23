import hashlib
import struct
import sys
from cryptography.hazmat.primitives import serialization

MAGIC = 0x424F4F54  # "BOOT"
HEADER_SIZE = 128

def main():
    if len(sys.argv) < 4:
        print("Usage: python3 sign_tool.py <in_app.bin> <out_signed.bin> <version>")
        sys.exit(1)

    in_path = sys.argv[1]
    out_path = sys.argv[2]
    version = int(sys.argv[3])

    with open(in_path, "rb") as f:
        app_data = f.read()

    

    image_size = len(app_data)
    entry_addr = 0x08020080
    sha256 = hashlib.sha256(app_data).digest()
    # Load private key
    with open("keys/ed25519_private.pem", "rb") as f:
        priv_key = serialization.load_pem_private_key(f.read(), password=None)

    # Sign the 32-byte SHA-256 digest -> produces exact 64-byte signature
    signature = priv_key.sign(sha256)
    assert len(signature) == 64
    signature = signature
    reserved = b"\x00" * 16

    header = struct.pack(
        "<IIII32s64s16s",
        MAGIC,
        version,
        image_size,
        entry_addr,
        sha256,
        signature,
        reserved,
    )
    assert len(header) == HEADER_SIZE, f"Header size mismatch: {len(header)}"

    with open(out_path, "wb") as f:
        f.write(header + app_data)

    print(f"Created {out_path}:")
    print(f"  Magic:      0x{MAGIC:08X}")
    print(f"  Version:    {version}")
    print(f"  Image size: {image_size} bytes")
    print(f"  SHA-256:    {sha256.hex()}")

if __name__ == "__main__":
    main()
