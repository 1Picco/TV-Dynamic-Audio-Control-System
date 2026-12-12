## Credits and Inspiration

This project was built upon and inspired by previous community projects:

* **Hardware & Concept Inspiration:** Inspired by the automatic volume control project created by popular tech YouTuber [GreatScott!](https://www.youtube.com/@greatscottlab).
* **Software Inspiration:** Based on the logic and concepts from the [MovieVolumeAdjust](https://github.com/cobrce/MovieVolumeAdjust.git) project by GitHub user [cobrce](https://github.com/cobrce).


# TV Dynamic Audio Control System

*This project is still under active development, and any contributions or help are welcome!*

An Arduino-based **automatic TV audio controller, IR remote bridge, and browser-controlled RGB status interface**.

## Why This Project Exists

TV audio can vary significantly in volume between different scenes and programs. This can be especially noticeable with modern movies, which are often produced in 5.1 or 7.1 surround sound and then downmixed to the TV's stereo speakers.

For example, a movie may have a scene with normal dialogue at a comfortable volume level. When the action suddenly picks up with gunshots or explosions, the audio can become far too loud. The viewer then has to manually lower the volume. When the movie returns to normal dialogue, the volume needs to be raised again.

This repeated volume adjustment is inconvenient and takes away from the viewing experience.

This device is designed to automate that volume adjustment.

It primarily monitors the audio coming from the TV and detects when the audio remains unusually loud for a sustained period. When loud audio is detected, it automatically lowers the TV volume. Once the audio returns to a quieter level, it restores the volume to its previous setting.

The device is intended to handle those sudden transitions between normal dialogue and loud action without requiring the viewer to constantly reach for the remote.

## Limitations of Microphone-Based Detection and Safeguards

Audio level detection is performed using a microphone, which means the system cannot distinguish between loud TV audio and other loud sounds in the room. For example, a conversation near the microphone can also be detected as loud audio and may trigger an automatic volume reduction.

To account for this limitation, automatic volume control can be disabled when it is not needed. When automatic volume control is disabled, the device sets the LED to a low-intensity red and uses a slow breathing effect that gradually transitions from the base red to white and back to red.

The automatic volume reduction is also limited to a maximum of **5 volume steps per detection**, preventing a false detection from causing an excessive volume reduction.


It also works as an **IR remote translator**: any existing remote control can be used to control the project, while the project translates selected commands into Samsung IR commands for the TV. This makes it possible to use a remote from any manufacturer to control a Samsung TV, while also assigning additional remote buttons to functions of the project itself.

The original hardware is built around an Arduino Pro Mini (3.3V / 8MHz / ATmega328P), a single protected 18650 Li-ion cell, an electret microphone with an MCP6002 peak/noise detector (or LM358 as a common alternative), an IR receiver/transmitter, and a common-anode RGB LED.

---

## Main Features

### Automatic TV volume control

The system continuously monitors the output of an audio detection circuit connected to the Arduino.

When loud audio is detected and confirmed, the controller sends Samsung **Volume Down** commands to the TV, up to a maximum of **5 steps** per detection.

When the audio becomes quiet again and the quiet condition is confirmed, it sends the same number of **Volume Up** commands to restore the volume to the level it had before the automatic reduction. If loud audio returns while the volume is being restored, the restore is aborted and the controller goes back to lowering.

The algorithm uses a state machine with separate detection and confirmation stages for:

* loud audio detection
* loud audio confirmation
* volume reduction
* waiting for silence
* silence detection
* silence confirmation
* volume restoration
* interruption of restoration when loud audio returns

The audio processing is intentionally non-blocking during normal operation and uses timers and counters rather than long blocking delays.

Automatic volume control can be switched on and off from the remote. While the TV is muted from the remote, listening is paused as well.

### IR remote bridge

Any supported remote can control a Samsung TV, and selected buttons are assigned to functions of the controller itself (see [Project-Specific Remote Functions](#project-specific-remote-functions)).

### Battery-powered operation with managed charging

A single 18650 cell powers the controller. The firmware measures the battery under load, starts and stops charging automatically, and sleeps when idle.

### RGB status LED and tone feedback

One RGB LED and a piezo buzzer form a compact status language. See [`Behavior_Feedback_Map.md`](Behavior_Feedback_Map.md) for the full meaning of every colour and tone.

### Browser-based Designer and Monitor

A single HTML page connects to the Arduino through the Web Serial API. Its **Effect Designer** tab designs and tests LED effects and tones, its **Status Monitor** tab shows a live audio plot and an event log while the controller keeps running normally, and its **Code Editor** tab searches the sketch and changes values in the `.ino` files. See [Browser-Based Designer and Monitor](#browser-based-designer-and-monitor).

---

## Audio Detection

The microphone is an **electret microphone**.

**MCP6002** circuit is used primarily as a **peak/noise detector**, rather than as a conventional audio amplifier.

The MCP6002 output is connected directly to the Arduino's analog audio input.

The software interprets the analog signal relative to two thresholds:

* `AUDIO_BASELINE_HIGH` (default 660)
* `AUDIO_BASELINE_LOW` (default 340)

Audio outside this range is treated as loud, while audio inside the range is treated as quiet. Readings between 490 and 510 are treated as the quiet baseline.

### Reaction control

A 10 kΩ potentiometer on `A1` controls the **reaction setting**.

It determines how quickly the system reacts after detecting loud audio and how quickly it reacts when audio becomes quiet again. The pot is sampled every 500 ms and mapped to a value between 3 and 32 (turning the pot up gives the faster setting). A short 4200 Hz tone confirms a change.

### Deadband control

The deadband is adjusted from the remote (the former deadband potentiometer was removed). Each step moves both thresholds by 40 ADC counts:

* **Deadband +** (up to 6 steps): `HIGH = 660 + 40·n`, `LOW = 340 − 40·n`. Larger changes are needed before audio counts as loud.
* **Deadband −** (up to 3 steps): the window shrinks, so the system reacts to smaller changes.

Reaching either limit gives a distinct white double-flash and tone. The deadband returns to its default after a power cycle or reset. The RGB LED shows the current direction while the deadband is not zero.

---

## IR Remote Control

The project has two IR functions:

1. **Receive commands from a remote control**
2. **Transmit Samsung IR commands to the TV**

The receiver is connected using the standard IR receiver configuration.

The IR transmitter uses an IR LED driven by an **NPN transistor**, with:

* 1 kΩ transistor base resistor
* 47 Ω IR LED series resistor

The project was developed around the Arduino-IRremote 3.x API (3.9).

### Remote translation

The system can receive commands from another manufacturer's remote and translate them into Samsung commands.

The original implementation uses a **Philips remote** as the user interface.

For example:

| Philips remote       | Project function / Samsung command    |
| -------------------- | ------------------------------------- |
| VOL−                 | Samsung VOL−                          |
| VOL+                 | Samsung VOL+                          |
| POWER                | Samsung POWER                         |
| OK                   | Samsung OK                            |
| PLAY                 | Samsung PLAY                          |
| PAUSE                | Samsung PAUSE                         |
| Other mapped buttons | Project-specific or Samsung functions |

The project therefore acts partly as a **Samsung remote clone**.

The IR command table can be extended to support additional remote buttons and Samsung TV functions.

The current implementation also contains a Samsung command reference and Philips command reference in `Utilities.ino`.

---

## Project-Specific Remote Functions

Several remote buttons are used for functions that belong to the controller rather than being forwarded directly to the TV. The codes below are the command byte of the Philips remote; the exact assignments are defined in `Remote_Control.ino`.

| Philips button | Code   | Function                                                                                       |
| -------------- | ------ | ---------------------------------------------------------------------------------------------- |
| VOL+ / VOL−    | `0x10` / `0x11` | Samsung VOL+ / VOL−. A single press flashes, a held button shows a steady colour      |
| \|<< / >>\|    | `0x2B` / `0x28` | Deadband − / +                                                                         |
| TTX/MIX        | `0x3C` | Tone feedback on/off                                                                           |
| MUTE           | `0x0D` | Tone on: automatic volume control on/off. Tone off: Samsung MUTE                               |
| SOURCE         | `0x38` | Charging start/stop                                                                            |
| STOP           | `0x31` | Hardware reset                                                                                 |
| EXIT           | `0x9F` | Display the battery voltage with the LED                                                       |
| RECORD         | `0x37` | Sleep immediately                                                                              |
| POWER          | `0x0C` | Samsung POWER, then sleep                                                                      |
| SMART          | `0xBE` | Delayed TV power off (30 minutes)                                                              |
| NETFLIX        | `0x76` | Toggle between the Jellyfin app and the TV source through the Samsung HOME menu                |
| MULTIVIEW      | `0x5D` | Toggle between the HDMI input and the TV source                                                |
| PLAY / PAUSE   | `0x2C` / `0x30` | Samsung PLAY / PAUSE                                                                  |
| CH LIST        | `0xD2` | Samsung CH LIST                                                                                |

All other mapped buttons (navigation, OK, BACK, HOME, OPTIONS, CH+/CH−, GUIDE, INFO, AD/SUBT and the digits) are translated through the Philips-to-Samsung lookup table in `Utilities.ino`, with the normal battery-colour blink as feedback.

### Delayed TV power off

The SMART button starts a **30-minute** countdown. The LED shows a dim yellow while it is armed. Any other remote command cancels it (VOL+ and VOL− do not). When the countdown ends, the controller sends Samsung POWER to the TV and goes to sleep.

---

## RGB Status Feedback

A single **common-anode RGB LED** provides visual feedback, supported by a piezo buzzer on `D11`.

The LED is used for several different purposes, including:

* IR command feedback
* battery status
* deadband adjustment
* charging status
* charging-voltage indication
* automatic volume reduction/restoration indication
* mute and automatic-volume-disabled indication
* delayed power-off indication
* sleep/wake indication
* battery-voltage display

The RGB feedback system uses both simple flashes/fades and a non-blocking RGB pattern state machine.

Battery voltage is represented visually using different colors and fade patterns: green at 3.58 V or more, yellow at 3.50 V or more, red below that.

See [`Behavior_Feedback_Map.md`](Behavior_Feedback_Map.md) for the complete list.

### Battery voltage display

The EXIT button displays the measured battery voltage using the RGB LED.

The voltage is displayed as three digits:

* whole volts — green
* tenths — yellow
* hundredths — red

White sequences are used to mark the beginning and end of the display. While charging, the stabilized voltage measured during the last charging pause is shown.

---

## Browser-Based Designer and Monitor

The project includes a single HTML page, `TV Controller – RGB & Tone Designer.html`. It connects directly to the Arduino through the browser's **Web Serial API**, so no software needs to be installed.

### Connecting

1. Open the page in **Google Chrome or Microsoft Edge** on a computer.
2. Connect the Arduino through its USB-to-serial adapter. Close the Arduino Serial Monitor or any other program using the same COM port.
3. Leave the baud rate at **57600** and click **Connect to Arduino**. The page remembers the last port and can reconnect to it without the picker.

The page sends a heartbeat every 2 seconds. A normal disconnect returns the controller to normal operation immediately. If the browser closes, the cable is unplugged or the heartbeat stops, the Arduino restores normal operation by itself after **5 seconds**.

A battery panel is always visible. It shows the battery voltage, an estimated charge percentage, a charging badge, and the start/stop charging thresholds reported by the firmware. Grab and shake the battery icon to request a fresh reading.

### Effect Designer tab

While this tab is active, normal IR processing, automatic audio control and ordinary LED feedback are suspended so they do not interfere with the effect being tested. Battery monitoring and charging management keep running, and the controller stays awake.

* Effects: **Static Color**, **Flash**, **Fade In**, **Fade Out**, **Tone / Beep** and **Repeat Tone**.
* Colour input: HSV picker, RGB sliders and numeric fields, HEX entry, and preset and custom palettes.
* A live preview, plus **Run on Arduino** and **Stop / Reset**. Static colours are applied immediately; with *Auto-run LED on change* enabled, other LED effects replay whenever a parameter changes.
* Saved effect recipes, kept in the browser.
* The matching Arduino statement is shown in a code box, for example:

  ```cpp
  led.flash(220, 220, 200, 50, 50, 2);
  MY_TONE(3300, 0, 25, 2, 35);
  ```

  Click **Copy Code** and paste it into the sketch. You can also paste a statement from the sketch into the box to load its settings. The Effect Designer does **not** modify the `.ino` files; use the [Code Editor tab](#code-editor-tab) for that.

The firmware only applies simple primitives; the browser does the sequencing (flashes, fades and multi-beep tones are sent as timed `RGB_SET` and `TONE_PLAY` commands). Keep the browser tab visible, because background tabs throttle timers.

### Status Monitor tab

The Monitor keeps the controller in normal operation (audio logic, IR, LED feedback) and blocks sleep while it streams data. The Designer and Monitor tabs are mutually exclusive.

* A scrolling plot of the audio min/max range at 25 Hz, the baseline band, the audio state machine state and the volume-reduction counter, with selectable time window, pause, history scrolling and hover inspection.
* An event log (volume steps, charging events, accepted IR commands, setting changes, battery readings) with category filters.
* **Export CSV** for samples and events.

### Code Editor tab

The Code Editor finds settings and functions in the sketch and lets you change them without opening each file by hand. It works without an Arduino connected. If one is connected, opening this tab returns the controller to normal operation.

#### Loading a sketch

The top panel holds the search bar, the two loading buttons and a status message:

* **Open sketch folder** loads the `.ino`, `.h` and `.cpp` files in the folder itself (subfolders are ignored). In desktop Chrome or Edge, changes can be saved straight back into that folder.
* **Choose files…** loads individual files. Changes can then only be downloaded.
* The status message after the buttons reads **No sketch loaded** until files are loaded. It then turns green and shows the number of files and, once you open a search result, the file you are working on, for example `3 files loaded · Remote_Control.ino`.

#### Searching and editing

* Type in the search bar to find functions, variables, comments and code lines, for example `stop charging`, `reset`, `loud`, `tone` or `remote control`. Click a result to open it.
* **Highlighted** numbers can be changed in place. **Grey** numbers are locked, such as pin assignments and serial or ADC setup.
* Charging voltages are range-checked: the stop value must be 3000–4200 mV and the start value 3000–4000 mV.
* **Blue** names open a variable and **green** names open a function. A green bar marks a changed line.
* In `REMOTE_CONTROL_MODE()`, **Add a new remote button** builds a new `case` from a Philips key, an optional Samsung command or your own code, and an LED blink.

#### Saving changes

The **Changes** panel lists every edited line, with **Revert** for each one and **Revert all**.

* **Save to sketch folder** writes the changed files and keeps a `.bak` copy of each previous version.
* **Download changed files** downloads them, so you can copy them into the sketch folder yourself.

The page cannot compile. After saving, click **Verify** and **Upload** in the Arduino IDE.

### Simulation mode (no hardware needed)

To try the page without an Arduino, add `?sim` at the end of the address in the browser:

```text
TV Controller – RGB & Tone Designer.html?sim
```

The page connects to a built-in simulated Arduino automatically, so there is no need to click **Connect to Arduino**.

The simulator answers the heartbeats and `THRESHOLDS_GET` (3.45 V / 4.20 V, not charging), returns a random battery voltage between 3.60 V and 4.10 V about 3 seconds after `VOLTAGE_REQUEST`, and plays every `TONE_PLAY` beep through the computer speaker. In the Monitor tab it streams made-up audio data (about 30 % loud) with a 660 / 340 baseline and a 5 Hz sample rate.

Not simulated: IR input, charging, sleep and monitor events. LED colours are shown only in the page's own preview, since there is no real LED.

### Serial protocol (57600 baud, newline-terminated)

| Browser → Arduino        | Purpose                                                          |
| ------------------------ | ---------------------------------------------------------------- |
| `EDITOR_HEARTBEAT`       | Enter Designer mode and keep it alive                            |
| `EDITOR_OFF`             | Leave Designer mode                                              |
| `MONITOR_HEARTBEAT`      | Normal operation plus data streaming, keep it alive              |
| `MONITOR_OFF`            | Stop streaming                                                   |
| `RGB_SET,R,G,B`          | Set the LED colour (Designer mode only)                          |
| `TONE_PLAY,freq,ms`      | One beep, up to 255 ms (Designer mode only)                      |
| `VOLTAGE_REQUEST`        | Request a fresh battery reading                                  |
| `THRESHOLDS_GET`         | Request the charging thresholds and charging state               |

| Arduino → Browser                  | Purpose                                                              |
| ---------------------------------- | -------------------------------------------------------------------- |
| `EDITOR_ACTIVE` / `MONITOR_ACTIVE` | Heartbeat acknowledged                                               |
| `EDITOR_INACTIVE`                  | Designer session timed out                                           |
| `VBAT,<mV>`                        | Battery voltage (always sent)                                        |
| `CHG,<0\|1>`                       | Charging state, on change (always sent)                              |
| `THRESHOLDS,<start_mV>,<stop_mV>`  | Charging thresholds                                                  |
| `A,<min>,<max>,<state>,<volSteps>` | Audio window, every 40 ms (Monitor only)                             |
| `CFG,<high>,<low>,<reaction>`      | Baselines and reaction, on change (Monitor only)                     |
| `E,<code>[,<arg>]`                 | Event (Monitor only), codes below                                    |

| Code | Event                                      | Code | Event                                   |
| ---- | ------------------------------------------ | ---- | --------------------------------------- |
| 1    | Volume down (arg = steps so far)           | 11   | Charging toggled by remote (arg 1/0)    |
| 2    | Volume up (arg = steps left)               | 12   | Manual start refused, battery full      |
| 3    | Loud audio confirmed                       | 13   | Accepted IR command (arg = code)        |
| 4    | Volume lowered, waiting for silence        | 14   | Tone feedback toggled                   |
| 5    | Restore aborted                            | 15   | Automatic volume control toggled        |
| 6    | Volume restored                            | 16   | TV mute toggled                         |
| 7    | Low voltage, charging started (arg = mV)   | 17   | HDMI source toggled                     |
| 8    | Charging paused for measurement            | 18   | Delayed power off armed                 |
| 9    | Charging complete                          | 19   | Battery voltage blink requested         |
| 10   | Charging resumed                           |      |                                         |

The audio state numbers are: 0 Init, 1 WaitForLoud, 2 LoudFound, 3 LoudConfirmed, 4 WaitForSilence, 5 SilenceFound, 6 SilenceConfirmed, 7 AbortingRestore.

---

## Code Formatter & Annotator

The repository also includes a standalone browser-based tool, [`Code Formatter & Annotator.html`](Code%20Formatter%20%26%20Annotator.html). It helps prepare source code for readability and documentation by applying a consistent formatting style, adding explanatory comments, and checking for common problems.

The tool runs entirely in the browser. It does not upload source code or send it to an external server, and it does not modify the original files on disk automatically.

### Opening the tool

1. Open `Code Formatter & Annotator.html` in a modern desktop browser.
2. Paste code into the editor, drag a supported file onto the editor, or click **Load file**.
3. Leave the language setting on **Auto-detect**, or select the language manually.
4. Use **Annotate** to add comments, or **Format** to apply formatting.
5. Review the result, then use **Copy** or **Save** to take the edited code out of the tool.

Supported file extensions for loading are `.ino`, `.cpp`, `.c`, `.h`, `.hpp`, `.html`, `.htm`, `.css`, `.js`, `.ts`, `.py`, `.json`, `.txt` and `.xml`.

The language selector provides **Arduino / C++**, **HTML with CSS and JavaScript**, **CSS**, **JavaScript** and **Python**, in addition to automatic detection. Python is recognized by the editor and typo checker, but annotation templates are not currently available for Python.

### Annotate

The **Annotate** function adds explanatory comments based on the structure and purpose of the code. It recognizes common constructs such as:

* CSS rules, media queries, declarations, custom properties and closing blocks
* HTML elements, sections and closing tags
* JavaScript functions, conditions, individual statements and closing blocks
* Arduino / C++ functions, conditions, statements and closing blocks

The tool can place comments above a code line or at the end of it, depending on the comment style represented by the template. It can also retain existing comments or replace them, according to the **Existing comments** setting.

### Template panel

The **Template** panel is central to how the tool works. It provides an editable sample that represents the desired formatting and commenting style.

1. Open the Template panel using the eye-shaped button in the toolbar.
2. Edit the sample to show the layout and comment style you want.
3. Use **Annotate** and **Format** to apply the template's style to the code in the main editor.

The tool examines the sample and uses its structure, indentation, spacing and comment placement as a guide. The sample can be edited without changing the source code in the main editor. Use **Reset** in the Template panel to rebuild the sample when needed.

### Format

The **Format** function applies the formatting style represented by the current template. Formatting options include:

* Indentation style and size
* Whitespace trimming, blank-line handling and file edges
* Brace placement
* Spacing around commas, keywords, braces, colons and comments
* CSS value normalization and expansion of compact CSS rules
* Spacing between block comments and alignment of end-of-line comments

Formatting and annotation are separate operations: **Format** changes layout and spacing, while **Annotate** adds explanatory comments. Both operations support **Undo**.

Before applying formatting, the tool checks JavaScript and CSS where applicable. If the formatting result would introduce a JavaScript or CSS parsing problem that was not present before, it stops and leaves the source unchanged.

### Code checks and typo detection

The tool also checks the edited code for a range of common issues. Depending on the selected language and code structure, these include:

* Unmatched or incorrectly paired braces, parentheses and brackets
* Unclosed quotes and comment or code blocks
* JavaScript syntax errors
* CSS syntax problems, unknown properties and invalid values
* Duplicate HTML IDs and references to IDs that do not exist
* CSS custom properties that are used but not defined
* Possible spelling mistakes in identifiers and property names

The **Typo check** option controls the spelling checks. The results are shown in a problem list; selecting an item takes the editor to the corresponding line. Some suggested spelling corrections can be applied directly.

These checks are intended as practical editing aids, not as a replacement for compiling, running or testing the project in its target environment.

### Editing and output

* **Load file** opens a supported local source file.
* **Undo** restores the previous editor contents after an annotation, formatting operation or correction.
* **Copy** copies the current editor contents to the clipboard.
* **Save** downloads the edited contents as a file.
* The editor also provides syntax highlighting, line numbers and file information.

The tool does not edit `.ino` or other source files in place. Review the result and copy or save it when you are satisfied with the changes.

---

## Modified RGBLed Library

This project includes a modified version of the **RGBLed Arduino library** originally created by **wilmouths**.

## License

This project is licensed under the **GNU General Public License v3.0** (GPL-3.0) — see the [LICENSE](LICENSE) file for details.

### Included Third-Party Libraries

* **RGBLed**: Based on the original library by [wilmouths](https://github.com/wilmouths/RGBLed.git) under **GNU GPLv3**. Includes custom performance and memory optimizations for AVR microcontrollers.
* **Arduino-IRremote**: Used under its respective open-source license.


### Modifications

#### 1. RGB color constants changed to `uint8_t` and `const`

The predefined RGB colors were changed from mutable `int` arrays to constant 8-bit values.

This better represents RGB data, which is inherently limited to the range `0–255`, and avoids allocating unnecessary storage for larger integer types.

#### 2. RGB and pin parameters changed to `uint8_t`

RGB values, brightness values, and LED pin parameters were changed from `int` to `uint8_t` where appropriate.

This more accurately represents the actual hardware values and reduces memory requirements on the ATmega328P.

#### 3. Brightness calculations changed to integer arithmetic

Brightness calculations were changed to use integer arithmetic instead of unnecessary floating-point operations.

The RGB LED only requires integer values between `0` and `255`, so floating-point precision provides no practical benefit here.

#### 4. Floating-point calculations removed from `fade()`

The original fade calculations used floating-point arithmetic.

The modified implementation performs the fade using integer calculations instead.

This reduces processing overhead and avoids pulling floating-point operations into a small AVR microcontroller application.

#### 5. `flash()` supports multiple flashes

The modified library adds a `count` parameter to the flash functions.

Examples:

```cpp
led.flash(RGBLed::RED, 200);
led.flash(RGBLed::RED, 200, 3);

led.flash(150, 140, 0, 30);
led.flash(150, 140, 0, 30, 100);
led.flash(150, 140, 0, 30, 100, 3);
```

The extended form allows separate control of:

* red
* green
* blue
* LED ON duration
* LED OFF duration
* number of flashes

For example:

```cpp
led.flash(150, 140, 0, 30, 0, 0);
           │    │   │   │   │  │
           │    │   │   │   │  └── count = 0 → automatically changed to 1
           │    │   │   │   └───── duration = 0 ms OFF time
           │    │   │   └───────── onDuration = 30 ms ON time
           │    │   └───────────── blue = 0
           │    └───────────────── green = 140
           └────────────────────── red = 150
```

This produces one flash using RGB `(150, 140, 0)`, with the LED ON for 30 ms and no OFF delay.

A `count` value below 1 is automatically treated as one flash.

#### 6. Flash timing changed to `uint16_t`

Flash timing values were changed to `uint16_t`.

This provides a suitable range for millisecond timing while using an appropriate unsigned integer type for the application.

#### 7. Fade loop modified for unsigned counters

The fade loops were adjusted to use unsigned counters where appropriate.

This better matches the non-negative nature of RGB brightness and timing values.

#### 8. `crossFade()` converted from floating point to fixed-point/integer arithmetic

The original `crossFade()` implementation used floating-point calculations.

The modified implementation uses integer/fixed-point calculations instead.

This significantly reduces floating-point processing on the ATmega328P while retaining the intended visual transition.

#### 9. `crossFade()` protected against `steps = 0`

The modified implementation explicitly protects against a zero-step fade.

This prevents invalid calculations such as division by zero.

#### 10. `gradient()` converted from floating point to integer arithmetic

The gradient calculations were also converted from floating-point calculations to integer arithmetic.

Again, this is sufficient because the final RGB output is limited to 8-bit values.

#### 11. Additional RGB range protection

The modified implementation includes explicit protection against RGB values exceeding the valid `0–255` range during calculations.

### Result

The modified RGBLed library retains the original library's basic functionality while being better suited to this project's resource-constrained AVR environment.

The main goals of the modifications are:

* lower memory usage
* less unnecessary computation
* elimination of floating-point calculations where they provide no useful benefit
* safer handling of edge cases
* additional flash-count functionality
* compatibility with the project's RGB feedback system

The modifications are project-specific and are maintained as part of this repository.

---

## Battery

The controller is powered by **one 18650 Li-ion cell**.

The charging circuit is based on a **TP4056 charging board with protection circuitry**. The protection circuitry on the TP4056 board provides the battery protection.

Charging is controlled by the Arduino through the TP4056 **enable/control input**.

The Arduino can therefore:

* start charging automatically when the battery is low
* stop charging when the battery reaches the configured full-charge threshold
* temporarily disable charging
* measure battery voltage while charging is paused
* manually toggle charging from the remote
* remember the charging state through EEPROM

### Why the system is battery powered

The battery isn't used merely to make the project portable.

During development, several different **5 V phone chargers/power supplies were tested as direct power sources for the Arduino**.

The tested power supplies introduced enough electrical/digital noise into the system to cause practical problems, including:

* unstable Arduino behavior
* false audio loudness triggers
* interference with IR decoding
* interference with IR transmission

The audio detector and IR system are particularly sensitive to this type of interference.

Using the 18650 battery as the actual power source provides a much cleaner and more stable supply for the controller.

The phone charger is therefore used **only to charge the battery**. The Arduino continues to operate from the battery while charging is taking place.

This arrangement provides a stable power input while still allowing the system to remain connected to a charger for automatic battery charging.

### Battery Voltage Measurement

Battery voltage is measured through a resistor divider (3.26 kΩ + 10 kΩ) connected to analog input `A3`. The ADC reference is not assumed: the real supply voltage is measured against the internal 1.1 V bandgap right before each reading, and a calibration offset (`BATTERY_VOLTAGE_OFFSET`) can be tuned against a multimeter.

For a more meaningful battery measurement, the Arduino switches an approximately **100 mA load across the battery** using a MOSFET, controlled by the `PIN_BATTERY_LOAD` output.

The normal measurement cycle, repeated every **30 minutes** (and again after waking from sleep or on request from the Designer):

1. Enable the approximately 100 mA battery load.
2. Wait for the voltage to settle (about 3 seconds in total).
3. Measure the battery voltage near the end of the load period.
4. Remove the load.
5. Store the measured voltage and report it as `VBAT` over serial.

Measurements are not made while charging.

### Charging control

The current code uses:

* **3.45 V** as the low-voltage charging-start threshold
* **4.20 V** as the charging-stop threshold

While charging, the controller pauses the charger every **30 seconds**, waits **5 seconds** for the voltage to stabilize, measures the battery, and decides whether charging should resume or finish. A manual start from the remote first measures the battery and is refused if it is already full.

The RGB LED and tone feedback are also used to indicate charging-related events.

---

## Power Management

The controller includes a low-power sleep system.

After **1 hour** of inactivity, the ATmega328P enters:

`SLEEP_MODE_PWR_DOWN`

Before sleeping, the ADC, USART, SPI, timers and TWI are disabled, brown-out detection is turned off, and the 3.3 V supply to external peripherals is cut through `A5`.

The IR receiver is the wake-up source. After waking, the controller listens briefly for a command. Only **POWER, OK, VOL+ and VOL−** are forwarded to the TV from this state; any of them keeps the controller awake in normal operation. Any other code sends it back to sleep with a red double flash.

Sleep is blocked while the Designer or Monitor is connected. The sleep system also supports an immediate sleep command from the remote (RECORD), and POWER sends the TV power command and then sleeps.

---

## Hardware Reset

The STOP button performs a **real hardware reset of the Arduino**, rather than merely resetting selected software variables.

A dedicated Arduino output (`D5`) pulls the Arduino `RESET` pin low through a 1 kΩ resistor.

---

## Persistent Settings

Several controller settings are stored in EEPROM so they survive a power cycle.

The current firmware stores:

* Jellyfin selection
* HDMI selection
* charging state

Each setting uses a small wear-levelling ring of 8 EEPROM slots, so writes are spread across several cells, and a value is only written when it changes.

The deadband, tone feedback and automatic volume control states are not stored and return to their defaults after a reset.

---

## Hardware Connections

The reference hardware uses the following connections:

| Arduino pin | Function                                         |
| ----------- | ------------------------------------------------ |
| `A0`        | MCP6002 audio/peak-detector output               |
| `A1`        | 10 kΩ Reaction potentiometer                     |
| `A3`        | Battery-voltage divider                          |
| `A5`        | Peripheral power switch (P-channel MOSFET, LOW = on) |
| `D2`        | IR receiver                                      |
| `D3`        | IR transmitter                                   |
| `D4`        | TP4056 charging control                          |
| `D5`        | Arduino reset control                            |
| `D7`        | Battery-load MOSFET                              |
| `D10`       | RGB LED red                                      |
| `D6`        | RGB LED green                                    |
| `D9`        | RGB LED blue                                     |
| `D11`       | Piezo buzzer (tone output)                       |

The RGB LED is a single **common-anode RGB LED**; no RGB driver module is required.

---

## Reference Hardware

### Controller

* Arduino Pro Mini
* ATmega328P
* 3.3 V
* 8 MHz

The software uses AVR-specific functionality for sleep and peripheral power control. The project can be adapted to other Arduino-compatible hardware, but the current source is written around the AVR/ATmega328P architecture.

### Audio

* Electret microphone
* MCP6002 peak/noise detector
* Audio detector output connected to `A0`

### Battery

* 1 × 18650 Li-ion cell
* TP4056 charging/protection board
* MOSFET-controlled approximately 100 mA load
* Battery-voltage resistor divider (3.26 kΩ + 10 kΩ)

### IR

* Standard IR receiver
* IR LED
* NPN transistor driver
* 1 kΩ transistor base resistor
* 47 Ω IR LED resistor

### User interface

* 1 × common-anode RGB LED
* 1 × piezo buzzer
* 1 × 10 kΩ potentiometer (reaction)
* Remote control

---

## Software Structure

The project is split into several `.ino` files for easier maintenance.

| File                                       | Purpose                                                                       |
| ------------------------------------------ | ----------------------------------------------------------------------------- |
| `TV_Audio_Control_V15_NOV_28_2026.ino`    | Main program, hardware definitions, global state and main loop                |
| `Automatic_Audio_Control.ino`              | Audio detection and automatic volume state machine                            |
| `Battery_Management.ino`                   | Battery measurement and charging management                                   |
| `RGB_Feedback.ino`                         | RGB feedback patterns and status indication                                   |
| `RGB_Feedback_Color_Edit.ino`              | Serial commands from the browser Designer and Monitor                         |
| `Monitor.ino`                              | Live monitor stream, battery and charging reports                             |
| `Remote_Control.ino`                       | Incoming remote command handling and Samsung command translation              |
| `Sleep_Management.ino`                     | Low-power sleep and IR wake-up handling                                       |
| `Utilities.ino`                            | Shared utilities, EEPROM handling, IR command tables, tones and IR filtering  |

The main loop is intentionally simple and calls the major subsystems repeatedly:

```text
Audio control
      ↓
Battery / charging management
      ↓
RGB feedback
      ↓
Delayed TV power off
      ↓
Status handling (Designer / Monitor serial link)
      ↓
IR processing
      ↓
Sleep management
```

The timing-sensitive parts of the system use `millis()`-based asynchronous timers and state machines where appropriate.

---

## Main Operating Concept

The overall system can be viewed as four cooperating subsystems:

```text
                   ┌──────────────────────┐
                   │   Electret Microphone│
                   └──────────┬───────────┘
                              │
                       MCP6002 detector
                              │
                              ▼
                    ┌──────────────────┐
                    │ Arduino / ATmega │
                    │                  │
                    │ Audio processing │
                    │ Battery manager  │
                    │ IR translator    │
                    │ Power management │
                    │ RGB feedback     │
                    └────┬────────┬────┘
                         │        │
                     Samsung IR   │
                         │        │
                         ▼        ▼
                        TV     RGB LED
```

The IR remote provides both TV-control commands and commands for the controller itself.

The controller can therefore function simultaneously as:

* an automatic TV volume controller
* a Samsung IR transmitter
* an IR remote translator
* a battery-powered standalone device
* a charging-managed portable controller
* a visual status interface

---

## Dependencies

The current project uses:

* **Arduino-IRremote**
* **RGBLed** — based on the original library by [wilmouths](https://github.com/wilmouths/RGBLed.git)
* standard Arduino `EEPROM`
* AVR sleep/power functionality

The current source uses the Arduino-IRremote 3.x programming interface.

The RGBLed source included with this project contains project-specific modifications described in the [Modified RGBLed Library](#modified-rgbled-library) section.

---

## Configuration

Important operating parameters are defined in the main sketch and supporting modules.

Examples include:

* audio high/low thresholds
* maximum automatic volume reduction
* reaction timing
* deadband range (`MAX_EXPAND_STEPS`, `MAX_SHRINK_STEPS`)
* battery-voltage thresholds
* battery measurement interval
* charging-check interval
* IR timing
* sleep timeout
* RGB feedback timing
* Monitor sample interval

These values can be adjusted to suit different hardware, room acoustics, TV behavior, battery characteristics, and user preferences.

---

### IR Code Inspection

The old compile-time `DEBUG` serial output has been removed; debugging is now done live in the browser with the Monitor tab.

One compile-time switch remains, for identifying remote codes:

* Set `IR_CODE_INSPECTION` to `1` to replace normal system operation with IR code inspection. Received IR signals are decoded and their protocol, address, command and raw data are printed to the Serial Monitor (57600 baud).
* Set `IR_CODE_INSPECTION` to `0` for normal system operation.

---

## Important Notes

### Samsung compatibility

The Samsung IR command set used by this project has been developed and tested with the following TV model:

**Samsung UE43RU7102KXXH**

The Samsung IR codes used by the controller are therefore specifically verified with this model. Compatibility with other Samsung TV models may vary depending on the IR command set implemented by the particular TV.

### Remote compatibility

The receiver is not limited conceptually to Philips remotes. The current firmware contains Philips command mappings, but the command-processing system can be adapted to other IR remote protocols and command codes.

### Battery hardware

The charging and protection circuitry must be appropriate for a single-cell 18650 Li-ion battery.

The approximately 100 mA load is part of the battery-voltage measurement system and should be implemented with suitable components and wiring.

The battery is intentionally used as the controller's power source because direct operation from the tested 5 V phone chargers introduced unacceptable electrical noise into the system.

### Hardware-specific pins

Changing the Arduino board or pin assignment requires corresponding changes in the source code.

The current reference implementation is specifically developed around an **ATmega328P-based 3.3 V / 8 MHz Arduino Pro Mini** and its AVR peripherals.

### RGBLed library attribution

The RGBLed library used as the basis for the project's implementation was originally created by **wilmouths**.

Original repository:

https://github.com/wilmouths/RGBLed.git

The RGBLed code in this project has been modified as described above. The original project remains credited as the basis of the library.

---

## Project Status

This is a personal/hobby electronics project developed iteratively around real hardware.

The current implementation focuses on:

* reliable automatic audio-based volume control
* practical Samsung IR control
* remote-control translation
* battery management
* low-power operation
* RGB and tone user feedback
* a browser-based Designer for effects, a live Monitor for tuning and a Code Editor for the sketch
* automatic recovery after serial disconnection
* persistent configuration

The design intentionally favors a relatively direct Arduino implementation over large software abstractions, making the behavior of the physical device easier to inspect and modify.
