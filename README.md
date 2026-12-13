Test Program for reading from CycloDS iEvolution flashrom.


Research into what is stored on flashrom thus far:

* 0x00 : Value that stores what "mode" the cart is as documented by the original thread that released the code for dumping flash. 02 for TWL rom mode (shows Cooking Coach rom), and 05 if using Mech Assault rom for NTR only mode.
* 0x01 : Always 0x01. Not known what this is for. Could be a part of the value stored for 0x0.

* 0x2002 - 0x1FFF : Usually 0xFF data but contains random data after initial flash process via the USB dongle this cart came with. After using the mode switch setting in the settings menu, this data is cleared to 0xFF and remains that way even when switching back to DS mode later.

* 0x2000 to 0x113FF : Encrypted blob of data? Unknown data. Possibly made use of by FPGA or hidden code of iEvo kernel.
* 0x11414 : 4 bytes of 0x00 data found in an area of 0xFF data. Might be used for something.

* 0x11800 to 0x5BFFF: Second blob of Encrypted data? Interesting note there appears to be non encrypted data at 0x38000 of this region

* 0x12000 : 0x1000 block of Mech Assault's blowfish key. (stored outside region where a copy of the rom is)
* 0x15F000 : Second copy of Mech Assault rom?

* 0x5C000 : First instance of Mech Assault rom.

* 0x5D600 : 0x48 block of Mech Assault's blowfish key. (stored inside region where first copy of rom is. Not found in any dedicated section of flash unlike the 0x1000 block)

* 0x5E800 : First 0x800 bytes of the 0x1000 blowfish key for Mech Assault. Location is relative to the first found rom section for MechAassult however it's been modified because data after the first 0x800 bytes are not blowfish key data.

* 0x68E00 : Banner for Mech Assault rom. Unlike other parts of the rom, there is only one instance of this data.

* 0x15F000 : Second instance of Mech Assault Rom.

* 0x160600 : Second copy of Mech Assault's 0x48 blowfish key block. (stored inside the second rom instance in the same way as the first instance)
* 0x161800 : Second copy of first 0x800 bytes of 0x1000 blowfish key block for Mech Assault. Stored in similar manner to the first instance of the Mech Assault rom.

* 0x16B000 : Stored copy of Cooking Coach rom. Note that unlike the Mech Assault rom, this one is only stored once.

* 0x16F000 : First Block of Arm9 Binary. The rest of the block locations has been documented via the blocktables found in arm9\binaries

* 0x170000 : First block of modcrypt region found at rom offset0x07583000 (also contains arm9i binary). Note if header is modified to have modcrypt/twl9i binary at a different offset, this block will show up at that offset in a rom dump.
* 0x172000 : Second block of modcrypt region. (each block is 0x1000 in size)
* 0x174000 : Third block of modcrypt region.
* 0x176000 : Fourth block of modcrypt region. More blocks may be assigned to this rom region however they have not been mapped out.

* 0x177000 : Banner for Cooking Coach Rom (0x23C0 in size as expected).

* 0x2E2000 : First block of Arm7 binary. The rest of the block locations have been documented via the blocktables in arm9/binaries.

* Data beyond 0x030B000 is assumed to contain the unused 0xFF data, arm overlays, and nitrofs data for Cooking Coach rom. However I will not be attempting to map out where all that is.



## Flash restore and custom banners

Use the `cycloFiles` directory on the SD volume selected by the tool.

- **A** dumps the full flash to `ievodump.bin`. This overwrites an existing file
  by that name, so keep a separate copy of your original dump.
- **SELECT** restores from an 8 MiB `ievodump.bin`. It reads one whole sector
  from the file before modifying that sector, skips unchanged sectors, and
  verifies the erase and the programmed data. A final pass compares all 8 MiB
  against the input.
- **START** force-rewrites just `0x200000–0x20FFFF` from the same dump,
  even if it already matches. It checks for all `FF` after erase and then
  compares the programmed sector against the input. Use a known-good dump
  from this cart. This does not erase or program any other sector.
- **L** runs the same one-sector diagnostic at `0x2E0000–0x2EFFFF`.
  On an erase readback mismatch, the tool polls the first bad byte without
  erasing again. Once that byte reads `FF`, it scans the whole sector again.
  All mismatches share one five-second readback deadline after the erase
  command returns. If it times out, the tool shows additional samples at
  3, 15, and 60 frames and stops without programming that sector.
- **Y** accepts a raw 0x23C0-byte DSi (TWL) banner named `banner.bin`, a raw
  0x840-byte DS (NTR) banner named `banner_ntr.bin`, or both. These are banner
  payloads, not 64 KiB sector images. The tool uses the documented Cooking
  Coach and MechAssault layout, preserves bytes outside each banner, and
  verifies each modified sector. A 64 KiB sector file from an earlier build
  must be trimmed to the banner payload before use.

An erase or readback failure stops the operation and reports the address,
expected byte and actual byte. Sectors already processed are not rolled back.

Host tests with simulated NOR flash:

```sh
g++ -std=c++11 -Wall -Wextra -Werror -Iarm9/source/ievo \
    tests/flash_ops_test.cpp arm9/source/ievo/flash_ops.cpp -o /tmp/ievo-flash-test
/tmp/ievo-flash-test
```

## Diagnostic build

The restore uses eight 8 KiB sectors below `0x10000` and 64 KiB sectors
above that. It verifies each changed sector after erase and after programming.
If the flash transport stalls, it reports the operation, target address,
actual bus address, and last status samples. ROMCTRL data ready has a 100 ms
limit. The stock flash completion poll has a 5 s erase limit and a 500 ms
program limit. A timeout stops further flash commands. Power-cycle before
trying again.

The low-level timeout handling can be tested without hardware:

```sh
cc -std=c11 -Wall -Wextra -Werror -Itests/mock_nds -Iarm9/source/ievo \
   tests/flash_bus_test.c arm9/source/ievo/ievo.c -o /tmp/ievo-bus-test
/tmp/ievo-bus-test normal
/tmp/ievo-bus-test ready
/tmp/ievo-bus-test busy
```
