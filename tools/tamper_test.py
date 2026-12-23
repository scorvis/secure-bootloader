import sys

def main():
    if len(sys.argv) < 2:
        print("Usage: python3 tools/tamper_test.py <app_signed.bin>")
        sys.exit(1)

    with open(sys.argv[1], "rb") as f:
        data = bytearray(f.read())

    # 1. Tamper payload (breaks SHA-256)
    bad_sha = bytearray(data)
    bad_sha[128] ^= 0x01
    with open("app_bad_sha.bin", "wb") as f:
        f.write(bad_sha)

    # 2. Tamper signature (SHA-256 passes, Ed25519 fails)
    bad_sig = bytearray(data)
    bad_sig[60] ^= 0x01
    with open("app_bad_sig.bin", "wb") as f:
        f.write(bad_sig)

    print("Generated:")
    print("  app_bad_sha.bin  (flipped 1 bit in firmware payload -> fails SHA-256)")
    print("  app_bad_sig.bin  (flipped 1 bit in Ed25519 signature -> passes SHA-256, fails Ed25519)")

if __name__ == "__main__":
    main()