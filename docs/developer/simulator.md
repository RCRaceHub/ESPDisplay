# Simulator and mock race day

## The display in a window

```
python dev.py simulate
```

Click for the menu. The first build takes a few minutes. On Windows it needs [WSL](local-setup.md#extras-for-the-simulator-and-tests), and Windows 11 or an up-to-date Windows 10 to show the window.

It runs the device's own code for reading race data, choosing the screen, drawing and touch. WiFi, memory limits, the weather sensor and the real panel can only be tested on a board.

The **Weather** screen has made-up readings. A copy of the pictures in `tools/mock/card` stands in for a microSD card. The settings page can change that copy, in `build/simulator-card`.

It starts with three profiles: the mock meeting through RC-Results, the same meeting through RCTC, and the real Glasgow RC page.

## Race controls

Open <http://localhost:8765> while it runs.

![Buttons to skip ahead, stop the race, drop the connection, start open practice and turn off today's meeting](../images/mock-controls.png)

The made-up meeting goes round by itself: countdown, grid, race, result, next race. **Start or end open practice** holds it while cars practise, for the RCTC profile. The link at the bottom opens the simulated display's settings page.

## Mock race day for a real board

To try a board when no meeting is on:

```
python dev.py mock
```

It prints an address for this PC. On the display's settings page, put it in **RCTC address** for an RCTC profile, or **Test address** for an RC-Results one. The board must be on the same WiFi as the PC, and Windows will ask to let Python through the firewall: allow it on private networks.

This needs only Python, not WSL. It uses the same port as the simulator, so run one at a time.

!!! warning "It is an imitation"
    The RC-Results side copies saved pages, and the RCTC side follows its API documentation. Working here isn't proof that it works with the real ones.
