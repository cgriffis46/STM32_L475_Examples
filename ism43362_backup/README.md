# ism43362_backup

The B-L475E-IOT01A as a passthrough between the PC and its Wi-Fi module's ROM
bootloader, so the module's firmware (Inventek's, on the module's STM32F205)
can be **read** and kept before anything changes it. Bare metal, registers
only, 2.2 KB.

What it does, from ST's UM2153 (Rev 5) pin table and the board's schematic:

| L475 | Net | Used as |
|---|---|---|
| PB6/PB7, USART1 | ST-LINK virtual COM port | the PC's side |
| PD8/PD9, USART3 | INTERNAL-UART3 | the module's UART |
| PB12 | ISM43362-BOOT0 | high: the module's ROM bootloader at reset |
| PE8 | ISM43362-RST | low: the module held in reset |
| PB14 | LED2 | see below |
| PC13 | B1, the blue button | bootloader / the module's own firmware |

At start the module is reset with BOOT0 high (reset 20 ms, then 200 ms to
settle, during which both sides' bytes are dropped). After that every byte is
relayed both ways at 115200 baud, 8 data bits, even parity. Nothing else is
ever sent to the PC.

LED2: **steady** = the bootloader should be listening (it blinks off on
traffic); **slow blink** = the module runs its own firmware; off = resetting.
B1 switches between the two (the module is reset each time).

This program never writes or erases anything. The PC tool can: see the warnings.

## Before you start

- **Wait for the test you're running to end.** Flashing this replaces the
  bring-up; flash the bring-up's .bin back afterwards.
- Keep the files you read **out of every repository**: they are Inventek's
  firmware. A folder of your own, outside the clones.
- Never remove readout protection. If the module's flash is read protected,
  removing the protection **erases the whole module**: its firmware is gone, and
  the Wi-Fi with it until an image is flashed back. With stm32flash use only
  `-r` (no `-k`, `-j`, `-u`, `-e`, `-o`, `-w`); with STM32CubeProgrammer only
  `-u` (upload) and `-ob displ` (no `-rdu`, `-ob RDP=...`, `-e`, `-w`, `-d`).

## Reading the module

1. Build (below) or take `ism43362_backup.bin`, and drag it onto the board's
   `DIS_L4IOT` drive. LED2 comes on steady.
2. Ask the bootloader who it is (nothing is read or written):

   ```bash
   stm32flash -b 115200 /dev/ttyACM0
   ```

   (Windows: `stm32flash -b 115200 COM5`, the ST-LINK's COM port.) An STM32F2
   says device ID 0x0411 (general knowledge). No answer at all: see
   "If it doesn't answer".
3. The option bytes, to see whether the flash is read protected (the RDP byte;
   0xAA is unprotected on the F2, general knowledge of ST's reference manual):

   ```bash
   stm32flash -b 115200 -S 0x1FFFC000:16 -r ism43362_optionbytes.bin /dev/ttyACM0
   ```

   If this or the next step is refused ("Failed to read memory"), the flash is
   protected: **stop there**. The backup then is a copy of Inventek's own image
   of the module's version (the board's module says C3.5.2.7).
4. The flash, twice, and compare:

   ```bash
   stm32flash -b 115200 -r ism43362_flash_1.bin /dev/ttyACM0
   stm32flash -b 115200 -r ism43362_flash_2.bin /dev/ttyACM0
   sha256sum ism43362_flash_*.bin
   ```

   stm32flash reads the whole flash its device table gives for the chip (1 MB
   for the F205's largest part); at 115200 baud a megabyte takes a few minutes.
   Optional: the OTP area (`-S 0x1FFF7800:528`) and the unique ID
   (`-S 0x1FFF7A10:12`).
5. With STM32CubeProgrammer instead (Windows):

   ```bash
   STM32_Programmer_CLI -c port=COM5 br=115200 P=EVEN -ob displ
   STM32_Programmer_CLI -c port=COM5 br=115200 P=EVEN -u 0x08000000 0x100000 ism43362_flash.bin
   ```

6. Press B1 (slow blink: the module runs its own firmware again), then drag the
   bring-up's .bin back onto the board.

## If it doesn't answer

- The ST-LINK's COM port may not pass even parity. Build with `-DHOST_8N1=ON`
  (or take `ism43362_backup_8n1.bin`) and add `-m 8n1` to stm32flash's command;
  the module's side stays 8E1.
- Press B1 twice (to the firmware and back): the module is reset into the
  bootloader again. The bootloader takes the first byte it sees (0x7F) to set its
  baud rate, so anything else sent first spoils it until the next reset.
- Not known here: which of the module's own UARTs the INTERNAL-UART3 lines reach,
  and whether that one is a bootloader port. ST's application note AN2606 lists
  USART1 (PA9/PA10) and USART3 (PB10/PB11, PC10/PC11) for the F2 (general
  knowledge); the module's pin names in ST's schematic include both.

## Building

```bash
cmake -S . -B build -G "Unix Makefiles" \
      -DSTM32_CMSIS_DIR=<CMSIS_5>/CMSIS/Core -DSTM32_DEVICE_DIR=<cmsis_device_l4>
cmake --build build
```

Or `-DSTM32CUBE_L4_DIR=...` (the STM32CubeL4 package), as the other examples.
`-DBACKUP_BAUD=57600` for a slower link (the bootloader detects up to 115200).

The relay's rings and the reset sequence are tested on the PC:

```bash
cc -std=c99 -Wall -Wextra -IInc test/relay_test.c Src/relay.c -o relay_test && ./relay_test
```

## Not verified

None of it has run on the board. From UM2153 and the schematic: the pins. From
general knowledge (ST's AN2606 and the F2's reference manual, not read here):
the bootloader's framing (8E1, 0x7F to start, up to 115200 baud), its ports,
the F2's addresses (option bytes, OTP, unique ID), RDP's values and device ID.
Not known: whether Inventek set readout protection, whether the module's
BOOT1 (PB2) lets BOOT0 start the bootloader, and whether the ST-LINK's COM
port passes parity. The clock is the L475's HSI16 (±1 % or so, general
knowledge), well within a UART's tolerance.
