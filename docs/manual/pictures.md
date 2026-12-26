# Logo and pictures

The display can show your club's logo while it starts, in breaks between races and when there is no meeting, and a logo, track map or any other picture on its own screen. They are kept on a microSD card in the display. Everything else works without one.

![Example logo at start-up](../images/picture-start.png)

## Sending them from your phone or PC

1. Put a card in the display: 32GB or less, formatted as **FAT32**.
2. On the same WiFi, open `http://rc-display.local` or either address at the top of the display's **Settings**.
3. Under **Pictures**, press **Choose** or **Replace** and pick a photo or logo. It can be any size and any kind your browser can open, such as JPG or PNG.
4. Look at the preview, which is what the display will show, and change it if you like:
    - **Size:** a logo starts above the bottom of the screen, where messages go. It can also be as large as it goes, or fill the screen.
    - **Background:** black or white, for a logo that is see-through or doesn't fill the screen. The page picks one that the logo can be read on.
5. Press **Send to the display**. If the page has [a PIN](settings.md#name-and-pin), type it at the bottom.

![The pictures on the settings page](../images/settings-pictures.png)

There is no need to press **Save**, and changes that you haven't saved stay on the page. The display uses the new picture straight away. It stands still while the picture arrives, usually for a second or two. **Delete** takes one off the card.

Your browser turns the picture into the kind of file the display needs, so the rest of this page is only for copying files to the card yourself.

## The files

| File | Where it shows |
|---|---|
| `logo.jpg` | At start-up, [in breaks and with no meeting](using.md#the-logo-in-breaks), and on the **Picture** screen if there is no `picture.jpg` |
| `logo2.jpg`, `logo3.jpg`, `logo4.jpg` | In breaks and with no meeting, taking turns with `logo.jpg`. For a national association or a sponsor, say |
| `picture.jpg` | On the **Picture** screen, such as a track map |

Any of them works without the others. If there is no `logo.jpg`, the display starts with the next one there is.

- **Size:** 320 x 240 pixels, landscape, fills the screen. Smaller ones sit in the middle on black. Larger ones are made to fit, up to 1280 x 960.
- **Format:** an ordinary JPG, not "progressive". PNG doesn't work, as reading it takes more memory than the display has to spare.
- **Which way up:** turn a phone photo in an editor and save it, as the display ignores the note phones add about which way up it is.
- **Look:** bold shapes on a dark background suit this screen. JPG has no transparency, so include the background. Keep the bottom 22 pixels clear, as messages cover them.

Windows may hide the end of a name, so a file that shows as `logo.jpg` can really be `logo.jpg.png`. In File Explorer, choose **View**, **Show**, **File name extensions** to check.

## Copying them to the card yourself

1. Use a card of 32GB or less, formatted as **FAT32**.
2. Copy the files to the card's main folder, not inside another folder.
3. Switch the display off, put the card in, and switch it on.

## Seeing it

Tap the screen, then **Picture**. To have it come up by itself, [add it to **Automatic**](settings.md#on-the-display), which skips it when there is no picture.

## If it doesn't show

Sending it from the settings page avoids most of these.

The Picture screen says what is wrong.

| Message | What to do |
|---|---|
| No memory card | Switch off, and push the card in again |
| Can't read the card. Is it FAT32? | Format it as FAT32 on a PC. That deletes what is on it |
| No picture | Send one from the settings page, or check the file's name, and that it's in the main folder |
| It isn't a JPG picture | Open it in a picture editor and save it as JPG. Changing the end of its name isn't enough |
| Save it as a JPG that isn't progressive | Save it again with "progressive" turned off |
| Save it again as an ordinary JPG | It's an unusual kind, such as one for printing. Open it in a picture editor and save it as JPG |
| Too large | Make it 320 x 240, or send it from the settings page |
| The file may be damaged | Copy it to the card again |
| Busy. Try again in a moment | It tries again by itself. To try at once, choose **Picture** in the menu again |

If `picture.jpg` can't be shown, the logo doesn't take its place. Fix or delete `picture.jpg`.

A logo that can't be shown is left out then. To see what is wrong with it, copy it to the card as `picture.jpg` for a moment.
