# Getting started

## What you need

- **The board:** a Cheap Yellow Display with resistive touch, model **ESP32-2432S028R**, 2.8", 320x240. It comes with an ILI9341 or an ST7789 screen chip, and the firmware works out which. It has been run on one with a newer ST7789; the others haven't been tried. The capacitive touch version (2432S028C) and the 2.4" and 3.5" boards are different and won't work without changes.
- **A USB cable that carries data**, with a normal USB-A plug at the computer end. The USB-C socket on some of these boards is reported not to power up from a USB-C to USB-C cable.
- **A computer** for the first install, and a phone to set up the WiFi.
- **5V USB power on the stand:** a charger, a power bank, or a 12V to 5V USB converter on the stand's lighting supply. Never connect 12V to the board itself.

## 1. Put the firmware on the board

Follow [Set up your PC](../developer/local-setup.md), which ends with one command that sends the firmware over USB. You only need to do this once: later versions can be [installed from a memory card](updating.md). Both ways keep your settings.

## 2. Connect it to WiFi

Setting up a second display? [Copy the settings on a memory card](settings.md#on-a-memory-card) instead, saved from the first one's own menu.

![WiFi setup screen](../images/wifi-setup.png)

1. On your phone, join the WiFi network **RC-Display-Setup**. It has no password, so do this somewhere you trust.
2. A page opens. If it doesn't, go to `http://192.168.4.1`.
3. Choose **Configure WiFi**, pick your network and enter its password.

The board only uses 2.4 GHz WiFi. On an iPhone hotspot, turn on **Maximise Compatibility**.

## 3. Choose what it follows

![Connected screen, with the address of the settings page](../images/wifi-connected.png)

1. On a phone or laptop on the same WiFi, open the address on the screen. `http://rc-display.local` works on most devices too.
2. Pick a **profile**. *Glasgow RC* follows that club on RC-Results. *RCTC* needs your timing laptop's address.
3. For another club, [choose it by name](settings.md#rc-results). This is on the settings page rather than in the WiFi setup, as the display needs internet to list the clubs.
4. Under **Display**, type **your name** as the race lists show it, or [find yourself in the heat lists](settings.md#find-your-transponders), so [**My races**](screens.md#my-races) can say when you race next.
5. Press **Save**.

## 4. Get ready for the track

Add the track's WiFi, or your phone hotspot, under **WiFi networks** on the settings page before you go. The display remembers several and joins one it can find.

- **RC-Results** needs internet.
- **RCTC** needs the display to be on the same network as the timing laptop, and no internet.
