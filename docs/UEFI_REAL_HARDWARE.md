# UEFI Real Hardware Guide

## Running on real x86-64 hardware

The UEFI port of FNAF 1 runs on any x86-64 machine with UEFI firmware that
supports the Graphics Output Protocol (GOP) and the Simple File System
Protocol. This includes most modern PCs, laptops, and tablets (Surface,
ThinkPad, etc.).

### Requirements

- x86-64 UEFI firmware (not legacy BIOS)
- FAT32 ESP partition with `EFI\BOOT\BOOTX64.EFI` and `EFI\BOOT\fnaf1.pak`
- A display mode of 1280x720 or larger (the game letterboxes otherwise)
- Optional: `AudioDxe.efi` from OpenCore (for sound)

### Building and installing

1. Build the UEFI image:
   ```sh
   make uefi
   ```

2. Copy the files to the ESP partition:
   ```sh
   cp build/BOOTX64.EFI /boot/efi/EFI/BOOT/BOOTX64.EFI
   cp fnaf1.pak /boot/efi/EFI/BOOT/fnaf1.pak
   ```

3. (Optional) For sound, copy `AudioDxe.efi` from OpenCore to
   `/boot/efi/EFI/BOOT/AudioDxe.efi`.

4. Boot from the ESP partition in your firmware's boot menu.

### Display modes

The game renders into a 1280x720 BGRA8 buffer. On screens that do not have
a native 1280x720 mode, the image is letterboxed (centred with black bars)
to preserve the 16:9 aspect ratio. On 3:2 or 4:3 displays the letterbox
bars will be larger, which is expected.

### Sound

Sound requires the `AudioDxe.efi` driver from OpenCore, which provides
`EFI_AUDIO_IO_PROTOCOL`. Without it the game runs silently. To enable
sound:

1. Copy `AudioDxe.efi` from OpenCore to `/boot/efi/EFI/BOOT/AudioDxe.efi`.
2. The driver will be loaded automatically at startup.

The mixer plays 16 simultaneous voices over 32 channels. Sound files are
loaded from the original `fnaf1.pak` and normalised to PCM16 stereo at the
device's sample rate.

### Input

- **Mouse**: look left/right by moving the cursor horizontally. Click the
  door and light buttons on the left/right edges of the office view.
  Move the cursor to the bottom strip to raise the camera tablet, click
  a camera label on the map to switch cameras. MUTE CALL is in the top-left
  corner.
- **Keyboard fallback**: Q/E = left/right light, Z/C = left/right door,
  Space = camera tablet, Esc = pause/back, Enter/arrows = menus.

### Saves

The game writes its progress to `\EFI\FNAF\fnaf_save` (INI file without
extension). Progress includes:
- `last_completed_night`: the night the player last completed
- `has_save`: whether a save exists (1 or 0)

The file is created on the first save and appended on every completed
night. On the next boot the menu will offer "Continue" if the file exists.

### Troubleshooting

- **Black screen or no video**: the firmware does not expose a usable
  GOP mode. Check that the display is at least 1280x720 and that the
  firmware supports GOP. Some older firmware may not work.
- **No sound**: `AudioDxe.efi` is missing from the ESP. The game runs
  silently without it.
- **Input not working**: UEFI `AbsolutePointerProtocol` is required for
  the mouse. Some firmware only exposes PS/2 relative mouse, in which
  case the keyboard fallback (Q/E/Z/C/Space/Esc/Enter) works.
- **Slow frame rate**: the perspective warp runs on CPU. On very slow
  hardware it may drop below 30 fps, but the game remains playable.

### Log file

The diagnostic log is written to `\EFI\FNAF\fnaf_log.txt` on the boot
device. It contains GOP mode info, input device status, frame timing,
and any errors. If the game fails to start, this file is the first place
to look.
