# Logo and pictures

The display can show your club's logo while it starts and in breaks between races, and a logo, track map or any other picture on its own screen. They come from a microSD card. Everything else works without one.

![Example logo at start-up](../images/picture-start.png)

## The files

| File | Where it shows |
|---|---|
| `logo.jpg` | At start-up, [in breaks](using.md#the-logo-in-breaks), and on the **Picture** screen if there is no `picture.jpg` |
| `logo2.jpg`, `logo3.jpg`, `logo4.jpg` | In breaks, taking turns with `logo.jpg`. For a national association or a sponsor, say |
| `picture.jpg` | On the **Picture** screen, such as a track map |

Any of them works without the others. If there is no `logo.jpg`, the display starts with the next one there is.

- **Size:** 320 x 240 pixels, landscape, fills the screen. Smaller ones sit in the middle on black. Larger ones are made to fit, up to 1280 x 960.
- **Format:** an ordinary JPG, not "progressive". PNG doesn't work, as reading it takes more memory than the display has to spare.
- **Which way up:** turn a phone photo in an editor and save it, as the display ignores the note phones add about which way up it is.
- **Look:** bold shapes on a dark background suit this screen. JPG has no transparency, so include the background. Keep the bottom 22 pixels clear, as messages cover them.

Windows may hide the end of a name, so a file that shows as `logo.jpg` can really be `logo.jpg.png`. In File Explorer, choose **View**, **Show**, **File name extensions** to check.

## Putting them on the card

1. Use a card of 32GB or less, formatted as **FAT32**.
2. Copy the files to the card's main folder, not inside another folder.
3. Switch the display off, put the card in, and switch it on.

## Seeing it

Tap the screen, then **Picture**. To have it come up by itself, [add it to **Automatic**](settings.md#on-the-display), which skips it when there is no picture.

After changing a picture, choose **Picture** in the menu again.

## If it doesn't show

The Picture screen says what is wrong.

| Message | What to do |
|---|---|
| No memory card | Switch off, and push the card in again |
| Can't read the card. Is it FAT32? | Format it as FAT32 on a PC. That deletes what is on it |
| No picture | Check the file's name, and that it's in the main folder |
| It isn't a JPG picture | Open it in a picture editor and save it as JPG. Changing the end of its name isn't enough |
| Save it as a JPG that isn't progressive | Save it again with "progressive" turned off |
| Save it again as an ordinary JPG | It's an unusual kind, such as one for printing. Open it in a picture editor and save it as JPG |
| Too large | Make it 320 x 240 |
| The file may be damaged | Copy it to the card again |
| Busy. Try again in a moment | It tries again by itself. To try at once, choose **Picture** in the menu again |

If `picture.jpg` can't be shown, the logo doesn't take its place. Fix or delete `picture.jpg`.

A logo that can't be shown is left out in breaks. To see what is wrong with it, copy it to the card as `picture.jpg` for a moment.
