
import re
import struct

def main():

    print("\n=== C BITMAP TO BMP CONVERTER ===\n")

    name = input("Bitmap name (e.g. settings_bitmap): ").strip()

    width = int(input("Bitmap width: "))
    height = int(input("Bitmap height: "))

    print("\nPaste your C bitmap array.")
    print("Enter END on a separate line when finished.\n")

    lines = []

    while True:
        line = input()

        if line.strip().upper() == "END":
            break

        lines.append(line)

    source = "\n".join(lines)

    # Extract hexadecimal bytes
    values = re.findall(
        r'0[xX]([0-9a-fA-F]{1,2})',
        source
    )

    if not values:
        print("\nERROR: No hexadecimal bitmap data found.")
        return

    data = bytes(int(value, 16) for value in values)

    # Adafruit GFX horizontal, MSB-first format
    row_bytes = (width + 7) // 8
    expected = row_bytes * height

    if len(data) != expected:
        print("\nERROR: Incorrect bitmap size.")
        print("Expected:", expected, "bytes")
        print("Received:", len(data), "bytes")
        return

    # BMP uses 4-byte aligned rows
    bmp_row_size = (width + 31) // 32 * 4
    image_size = bmp_row_size * height

    pixel_offset = 14 + 40 + 8
    file_size = pixel_offset + image_size

    filename = name + ".bmp"

    with open(filename, "wb") as bmp:

        # BMP file header
        bmp.write(b'BM')
        bmp.write(struct.pack('<I', file_size))
        bmp.write(struct.pack('<HH', 0, 0))
        bmp.write(struct.pack('<I', pixel_offset))

        # BITMAPINFOHEADER
        bmp.write(struct.pack(
            '<IiiHHIIiiII',
            40,
            width,
            height,
            1,
            1,
            0,
            image_size,
            2835,
            2835,
            2,
            2
        ))

        # Monochrome palette: black, white
        bmp.write(bytes([
            0, 0, 0, 0,
            255, 255, 255, 0
        ]))

        # BMP rows are stored bottom-to-top
        for y in range(height - 1, -1, -1):

            row = bytearray(bmp_row_size)

            for x in range(width):

                byte_index = y * row_bytes + x // 8

                bit = (
                    data[byte_index] >>
                    (7 - (x % 8))
                ) & 1

                # BMP 1-bit pixels are MSB-first.
                if bit:
                    row[x // 8] |= 1 << (7 - (x % 8))

            bmp.write(row)

    print("\nSUCCESS!")
    print("Created:", filename)
    print("Dimensions:", width, "x", height)
    print("Bitmap bytes:", len(data))
    print("BMP size:", file_size, "bytes")


if __name__ == "__main__":
    main()
