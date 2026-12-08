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

* 0x177000 : Banner for Cooking Coach Rom (0x23C0 in size as expected).
