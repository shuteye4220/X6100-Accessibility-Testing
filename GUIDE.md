# Using the X6100 by ear

A guide for blind operators to the Xiegu X6100 with the OpenX6100 firmware and this fork's speech. It tells you what you press and what the radio says, not what is on the screen. Quoted text is what you hear.

Start with "Finding your way around the radio" to learn where the keys are. The hand microphone's key layout isn't covered yet, so get a sighted or tactile tour of it.

## Finding your way around the radio

This layout is based on Ian Spencer's audio walkaround of the X6100 (spencerweb.net). Hold the radio with the screen facing you. Left and right are as you hold it.

### Front panel

The display fills the middle, from near the top to well down the panel.

- **Below the display:** five keys in a row, **F1** to **F5** from left to right. Their job depends on the page the radio has loaded.
- **Right of the display:** the loudspeaker at the top, and the large **main tuning knob** below it. Just to the left of the knob, above it, is the small **LOCK** key.
- **Left of the display:** from the top-left corner, move your finger down and to the right at 45 degrees to reach the **VOL** knob. Going straight down from there you find:
  1. A small light on the left, which is green when receiving and red when transmitting. To its right is the elongated **POWER** key: hold it about a second to turn the radio on, and again to turn it off.
  2. A pair of keys: **GEN** on the left, **APP** on the right.
  3. A pair of keys: **KEY** on the left, **MSG** on the right.
  4. A pair of keys: **DFN** on the left, **DFL** on the right.
  5. Below and between DFN and DFL, the **MFK** knob.

### Top edge

From the left end, near the front, there is a square **PTT** key for handheld use, then a small screw head. Further right are two long keys side by side: **band down**, with an arrow to the left, and **band up**. In front of them, toward you, are three small keys: **AM**, **CW**, **SSB**.

Past a second screw head, near the right end, is a block of six keys in two rows of three:

- **Back row, left to right:** **A/B**, **PRE**, **ATU**.
- **Front row, left to right:** **V/M**, **AGC**, **FST**.

### Left end

- **Top:** the BNC antenna socket.
- **Below it:** I/Q out, for SDR software on a computer.
- **Below that, slightly left:** the DC power input, 9 to 15 volts and never more than 15. It powers the radio and charges its battery.
- **Next to it:** a fold-out stand. There is another at the right end, so the radio can sit tilted on a desk.

### Right end

- **Nearest the front, from the top:**
  1. The **microSD card slot**, just back from the front panel. Your firmware card goes here.
  2. A USB-C device port, for a computer.
  3. A USB-C host port, for a keyboard or mouse.

  Neither USB-C port charges the radio or powers it. Charging is only through the DC input on the left end.
- **Further back, from the top:**
  1. A square RJ45 socket for the hand microphone, level with the card slot.
  2. 3.5 mm ACC (accessory interface).
  3. 3.5 mm key jack, for a straight key or paddle.
  4. 3.5 mm stereo speaker or headphone jack.
- **Furthest back:** the second fold-out stand.

Some keys work differently in this firmware than in the walkaround, which describes the original firmware:
- A press of VOL switches what the knob adjusts, rather than stepping through AF, RF and squelch.
- PRE turns the preamplifier on and off with a press, and the attenuator with a hold.

See Front panel for what each key does here.

## Getting started

1. **Get the image.** Go to the Releases page of shuteye4220/x6100-accessibility-testing on GitHub. Builds named "Accessibility additions" use the RHVoice voice. Builds named "eSpeak" use eSpeak, which is faster and more robotic. Download `sdcard.img.zip` from the newest build and unzip it.
2. **Write it to a microSD card.** On Windows, use Rufus or balenaEtcher. On Linux, run `sudo dd if=sdcard.img of=/dev/sdX bs=4M conv=fsync status=progress`, with your card's device in place of sdX. Everything already on the card is erased.
3. **Start the radio from the card.** With the radio off, put the card in the microSD slot, at the right end nearest the front. Then hold POWER for about a second. The radio is silent while it starts, and the first start takes longer. After a minute or two you hear "Radio ready", then the frequency and mode. If it stays silent for more than three minutes, write the card again.
4. **Turn the speech off, or back on.** Hold **DFN**. Each hold moves to the next voice mode and says it:
   - "Voice mode: always"
   - "Voice mode: only with the screen off"
   - "Voice mode: off"

   With "only with the screen off", press **POWER** briefly to turn the screen off ("Display off"), and the voice speaks. Hold **POWER** to turn the radio off ("Power off").
5. **Set up your readout keys.** The readouts (see Readouts) speak only when you ask, so put them on long presses:
   1. Press **APP** until you hear "Application page 2".
   2. Press **F5**. You hear "Settings window".
   3. Press **F2**. You hear "Interface".
   4. Turn the **MFK** to "KEY long press".
   5. Press the MFK to open the list, turn it to "Speak here", and press it again to choose.

   Do the same for "GEN long press" with "Speak status". You can also use "HMic F2 press" with "Speak meters". Press the **VOL** knob to close the window.
6. **Make the voice faster or slower.**
   1. Press **APP** until you hear "Application page 2".
   2. Press **F5** ("Settings window"), then **F3** ("Voice").
   3. Turn the **MFK** until you hear the rate. It is the second item, after "Voice mode":
      - With eSpeak, "Voice rate, words per minute": 80 to 450, default 175.
      - With RHVoice, "Voice rate": 50 to 150, default 100.
   4. Press the MFK. You hear the rate, "editing, steps of 1".
   5. Turning now changes the rate, and it takes effect at once. For bigger changes, press again for "Steps of 10", and again for "Steps of 100". A fourth press goes back to steps of 1.
   6. Hold the MFK until you hear the rate without "editing". That ends the change.

   Pitch and volume are the next two items, and work the same way. Press **VOL** to close Settings.
7. **Learn the keys anywhere.** On any page, the readout "Speak keys" tells you what F1 to F5 do.

### Getting back to the main screen

The main screen is the radio with no window open. The VOL and MFK knobs then change their settings, and F1 to F5 hold a page of settings.

- **Press VOL** to close the window you are in. You hear the name of the page that was there before, such as "Application page 2".
- **Press GEN** to close whatever is open, from anywhere. You hear a Volume or MFK page, which means you are on the main screen.
- **"Selection mode" when you press VOL** means you were already on the main screen. Press VOL again to hear "Edit mode", where turning VOL changes the volume.
- **Speak status** (see Readouts) tells you the frequency and mode once you are there.

Settings are saved on the card. If speech stops entirely and the radio still receives, hold **LOCK** for a soft reset (see Known limits).

## How it talks

- **Interruptions.** New speech cuts off old speech, so turning a knob quickly gives you only the last value.
- **Frequencies** are said in megahertz with the zeros after the point kept: 14.074 is "14. 0 74", 14.005 is "14. 0 0 5".
- **Callsigns and abbreviations** are spelled out: "C Q D E V E 3 X Y Z".
- **Pop-up messages** are read aloud ("Wrong WiFi password"). Turn this off in Settings, Voice, "Speak pop-up messages".
- **Silence on transmit.** Nothing is spoken while a digital mode (FT8, JS8, SSTV, Winlink and others), a voice message or a Bluetooth headset is transmitting, because the speech would go out on the air. What was missed is said afterwards, or on request. To keep speech going while transmitting, connect Bluetooth headphones and turn on "Speech to Bluetooth" (see Voice settings). Speech then goes only to the headphones, where it can't reach the transmitter.
- **Two presses for some actions.** Recording, playing back, sending a message, beaconing, SWR scan and auto-tune take two presses. The first press tells you what will happen ("Ready to record, press again to start"). The second press does it silently.
- **Unused keys.** An empty function key says "Not used". A key that does nothing at the moment, blank or greyed out on screen, says "Not available now" (or its name and "disabled"). Wi-Fi's Connect does this until you pick a network.
- **Windows say their keys.** As a window opens you hear its name, then, with "Read function keys" on, what F1 to F5 do.

## Front panel

### Main tuning knob

Turning it changes the frequency, and the frequency is said when you stop. Going into another band, or out of band, is said too.

### Mode keys

- **SSB** switches between "LSB modulation" and "USB modulation". Holding it gives the digital variants, "USB digital modulation" or "LSB digital modulation".
- **CW** switches between "CW modulation" and "CWR modulation".
- **AM** switches between "A M modulation" and "N F M modulation".

### Band keys

Band up and band down say the band and the frequency: "40 meters CW, 7. 0 30".

### Other keys

- **PRE.** A press gives "Preamplifier on" or "Preamplifier off". Hold it for "Attenuator on" or "Attenuator off".
- **AGC.** Each press gives the next setting: "Auto gain slow mode", "fast mode", "auto mode", then "Auto gain off". Hold it for "Split on" or "Split off".
- **FST.** A press gives "Frequency step 100 herz" for the next step up. Hold it for the next step down.
- **ATU.** A press gives "Auto tuner on" or "Auto tuner off". Hold it to tune, and press once more afterwards to hear "Auto tuner tuning complete, S W R 1.2 to 1". See Known limits.
- **A/B.** A press gives "V F O A" or "V F O B". Hold it for "V F O cloned from A to B".
- **LOCK.** A press gives "Frequency locked" or "Frequency unlocked". Holding it is the soft reset.
- **POWER.** A press gives "Display off" or "Display on". Hold it for "Power off".
- **V/M.** A press gives "VM parameters" and loads the memory keys: F2 to F5 are memories 1 to 4 on page 1, and 5 to 8 on page 2. A press of a memory key gives "Memory 3 loaded". Holding one gives "Memory 3 stored".

### Group keys and F1 to F5

Each group key loads a set of pages onto F1 to F5. In most sets, F1 is the page key: a press goes to the next page and a hold to the previous one, and the page says its name. With Settings, Voice, "Read function keys" on, the page name is followed by what F2 to F5 do. A press of F2 to F5 says the setting and its value.

- **GEN:**
  - "Volume page 1": volume, squelch, RF gain, power.
  - "Volume page 2": mic selector, hand-mic gain, internal-mic gain, monitor level.
  - "MFK page 1": RIT, XIT, spectrum zoom, antenna.
  - "MFK page 2": AGC hang, knee, slope, compressor.
  - "MFK page 3": IF shift.
  - "MFK page 4": VOX on, gain, anti-gain, delay.

  Holding a setting key moves it between the knobs: "Added to volume encoder", "Moved to MFK encoder", "Removed from MFK encoder".
- **APP:**
  - "Application page 1": RTTY, FT8, SWR Scan, GPS.
  - "Application page 2": Recorder, QTH, Callsign, Settings.
  - "Application page 3": Wi-Fi, Bluetooth, JS8, WeFax.
  - "Application page 4": SSTV, Channels, WSPR, PSK31.
  - "Application page 5": Olivia, JTTY, NavTex, DSC.
  - "Application page 6": Winlink.
- **KEY:**
  - "Key page 1": key speed, volume, train, tone.
  - "Key page 2": key mode, iambic mode, QSK time, ratio.
  - "CW page 1" and "CW page 2": the CW decoder, its tuner and SNR, CW peak, and CW zap.
- **MSG** opens the message window for the mode you are in: CW messages in CW, voice messages in SSB, AM or FM. "Not used in this mode" in the others.
- **DFN:**
  - "D N F page": the notch filter.
  - "N B page": the noise blanker.
  - "N R page": noise reduction.
- **DFL** ("DFL parameters"): the filter's low edge, high edge and bandwidth.

These are the default long presses. You can change them in Settings, Interface.

- **GEN:** screenshot.
- **APP:** the Recorder window.
- **KEY:** nothing.
- **MSG:** "Audio recorder on" or "Audio recorder off".
- **DFN:** voice mode.
- **DFL:** battery info.

### VOL knob

Turning it changes the volume, or whichever setting is on the knob, and says the value ("Audio level 20"). A press gives "Selection mode", and turning then picks which setting the knob changes. Press again for "Edit mode". In most windows, a press of VOL closes the window.

### MFK knob

On the main screen it works like VOL, for the settings on the MFK pages (RIT, zoom and others): a press switches between "Selection mode" and "Edit mode". In windows (Settings, Wi-Fi, lists) it moves:

1. Turn to move between items. Each one says its name and value.
2. Press to change an item. How it works depends on the kind of item:
   - **On or off:** the press switches it, and the new state is said.
   - **A list:** the press opens it ("editing"). Turn to hear the choices, and press to choose one.
   - **A number:** the press starts editing ("editing, steps of 1"), and turning changes the value. Each further press makes the step ten times bigger ("Steps of 10", "Steps of 100", then back to 1). Hold the MFK to finish. You hear the value again without "editing".
   - **A slider:** the press starts editing. Turn to change it, and press again to finish.

   Changes take effect as you make them; there is nothing to save.

### On-screen keyboard

For callsign, QTH, names and passwords. Turn the MFK to move across the keys. Each key is said ("A", "space", "backspace", "enter", "numbers", "close keyboard"). Press to type it. "Cancelled" when you leave without saving. A USB or Bluetooth keyboard is easier (see Keyboard).

## Hand microphone

The key names below are the firmware's. The names printed on your microphone may differ slightly.

- **1 to 9.** A press gives "Memory 4 loaded". Hold one for "Memory 4 stored".
- **UP and DOWN.** A press steps the frequency. With channels saved, a press goes to the next or previous channel instead ("Channel 40m net"). Hold for band up or down.
- **V/M** opens or closes the Channels window, even over an app.
- **GENE.** Broadcast info for the frequency you are on, for shortwave listening: "Radio Example, 2 of 3. 9580 kilohertz, 14 00 to 15 00 U T C. Language English, target Asia, daily". Press again for the next match, or "No station scheduled".
- **NW** saves the frequency as a channel: "Channel saved, Radio Example".
- **SPCH.** "Frequency locked" or "Frequency unlocked".
- **TUNER.** A press switches the tuner on or off. Hold it to tune.
- **XFC** switches VFO.
- **F-INP.** "Enter frequency". Type the digits on the microphone keypad (each one is said), then press F-INP again. You hear "Frequency has been set" or "Incorrect frequency".
- **F1.** A press is frequency step up, and a hold is step down.
- **F2** listens for a spoken command by default (see Spoken commands, under Apps). Both F1 and F2 can be set in Settings, Interface.

## Readouts

Readouts speak even with the voice mode off, because you asked for them. Put them on long presses or hand-mic keys in Settings, Interface, or use a keyboard.

- **Speak status:** VFO, band, frequency, mode, filter, power, and split or lock if on. Then what the screen's indicator row shows: the AGC setting, and whichever of preamp, attenuator, noise reduction, noise blanker, notch, tuner, RIT or XIT (with its offset) and Wi-Fi are on. Last, the other VFO's frequency.
- **Speak meters:** the S-meter. In CW with CW peak on, how far the signal is from your tone ("50 hertz above your tone"). Also power, SWR and ALC of your last transmission.
- **Speak keys:** the page name and what F1 to F5 do.
- **Read decoded:** the last text received (RTTY, CW decoder, JS8, Olivia, PSK31, JTTY, WSPR's spots, NAVTEX).
- **Speak time:** clock and date.
- **Speak memory:** free memory, what the firmware uses, and swap.
- **Speak signals:** the three strongest signals in the spectrum around you, each with its frequency, how far it is from where you're tuned, and how far it stands over the noise: "3 strongest of 7 signals. 14. 0 76, 1.2 kilohertz above, 22 decibels over the noise. ...". It covers what the screen's spectrum shows, 50 kilohertz either side at the widest. Zoom in for more detail (Spectrum Zoom, on GEN's MFK page 1). A voice between words still counts, because the readout uses the spectrum's peak hold. Nearby bumps closer than 3 percent of the width are taken as one signal. In PSK31 it covers that window's own waterfall, as audio frequencies: "3 signals. 1203 hertz, 22 decibels, you are on it. 1510 hertz, 14 decibels. ...". While transmitting, and in the other windows with their own waterfall (JS8, Olivia, JTTY, WSPR), it says "No spectrum here".
- **Speak here:** whatever matters where you are:
  - In FT8, the selected message.
  - In JS8, the status and the selected station.
  - In Channels, the selected channel.
  - In GPS, Winlink, SSTV, WeFax, Olivia, PSK31, JTTY, WSPR and NAVTEX, their status.
  - In DSC, the channel and the selected call. With a call open, the next part of it.
  - In other windows, the item you are on.
  - With RTTY or CW text showing, the last text.
  - Anywhere else, the status.
- **Battery info:** the battery, and whether external power is connected and charging: "Battery 7.9 volts, 64 percent. No external power." or "Battery 7.4 volts, 62 percent. External power 13.6 volts, charging." While charging, the percentage is the thing to watch: the voltage stays close to 7.4 for most of a charge.

## Settings

APP, page 2, F5. You hear "Settings window". F1 to F4 choose the tab: "General", "Interface", "Voice", "Info". Use the MFK as described under MFK knob, and the VOL press to close.

- **General:** clock, backlight, audio gains, line in and out, CESSB, compressor, transverter, TX calibration.
  - **"Charger"**, near the end: On (the default) charges from external power, Off never charges, and Shadow charges only while the radio is switched off.
- **Interface:** long presses and hand-mic keys, timeouts, frequency acceleration, spectrum and display options.
- **Voice:**
  - "Voice mode"
  - "Voice type" or "Person": the voice
  - "Voice rate", "Voice pitch", "Voice volume"
  - "Interrupt speech" and the interrupt delays: how soon new speech cuts in
  - "Full announce every": how often a repeated prompt is said in full
  - "Read function keys"
  - "Speak pop-up messages"
  - "Read decoded text": off, text modes only, or all including CW
  - "Typing echo": off, characters, words, or both
  - "Speech to Bluetooth headphones", the last item, off by default: with it on and Bluetooth headphones connected, all speech goes to the headphones and nowhere else. The radio's speaker, or headphones in its own jack, keep the receiver audio. Speech never reaches the radio's audio path, so it goes on while transmitting, recording or keying a digital mode. Without headphones connected, speech goes through the radio as usual, silent on transmit. The radio looks for the headphones every three seconds, so allow a moment after connecting them. Bluetooth adds a fraction of a second of delay to the speech.

## Keyboard (USB or Bluetooth)

The keyboard works like a screen reader's. The voice key is **Caps Lock** or **Insert**: hold it and press:

- **Space:** speak here.
- **S, M, T, B, U, G, K:** status, meters, time, battery, memory, signals, keys.
- **R:** the last text received.
- **Left and Right:** previous or next character of received text.
- **Control+Left and Control+Right:** previous or next word.
- **Up and Down:** previous or next line.
- **Home and End:** first or newest line.
- **C, W, L:** current character, word or line.
- **Enter:** read from here to the end.
- **E:** typing echo.
- **A:** reading text aloud.
- **H:** help on these keys.

**F1 to F5** on the keyboard are the five keys under the screen: a tap presses one, and holding it (about half a second), or Shift with it, is a long press, as on the radio. With the voice key, F1 is help instead. In the JS8 window, **Alt 1 to Alt 0** send its saved messages 1 to 10.

Tap **Control** to stop speech. Double-tap Caps Lock for a real caps lock. Page Up and Page Down change band, F switches to frequency entry, and Scroll Lock locks the frequency. "Keyboard connected" or "Keyboard disconnected" tells you it was found.

## Apps

Every app window says its name when it opens. F1 is usually its page key, and "Speak keys" lists the rest. A press of VOL, or of the app's own Close key, closes it.

### RTTY

APP page 1, F2. You hear "Teletype window". Received text is read as it comes in, in phrases.

- **Page 1:** Rate, Shift, Center and Reverse. Hold Center to snap onto the signal nearest your center: "on the signal, centre 1615 Hz".
- **Page 2:** Next, squelch, Macros and Menu, as in PSK31 below. Press squelch, then turn the MFK: "Teletype squelch 40". The key's label gives the level it is hearing now, so read the keys on a quiet spot and set the squelch a little above that. Noise then stops being read as letters.
- When a transmission ends you hear "Sent", or "Transmission stopped".

### FT8, FT4 and FT2

APP page 1, F3. It opens with the mode and frequency ("F T 8, 14. 0 74"). Turning the MFK reads each message with its signal report, and your own as "You sent". Speak here repeats the selected one. Press the MFK on a message to answer it: "Next transmit, VE3XYZ K1ABC FN42". You also hear "Q S O saved with VE3XYZ, sent -10, received -12".

- **Page 1:** "Show all stations" or "Show C Q only", "Mode F T 4", "F T 2" or "F T 8", TX CQ and TX call ("TX call enabled", "TX C Q disabled").
- **Page 2:** "Hold frequency", "Auto", force QSO save, and Show Map. On the map, the MFK goes through the stations, left to right: "V E 3 X Y Z, F N 2 5, minus 12 decibels, 420 kilometers, bearing 65". Press it to call one.
- **Page 3:** CQ modifier, time sync ("Time synchronized"), PSK Reporter (who hears you), and Freq list: all the frequencies of the mode, read as you turn. Press to tune.

### SWR Scan

APP page 1, F4. You hear "SWR scan window". The Run key arms: "S W R Scan, press again to start". The result is "Scan complete, lowest S W R 1.3 at 7100 kilohertz, highest...". There are also Span and Scale keys. See Known limits.

### GPS

APP page 1, F5. It opens with "GPS window" and a summary: fix, grid in phonetics, satellites, UTC. The keys are Summary, Grid, Position, Time and Sats. Turning the MFK reads one row at a time. A gained or lost fix ("GPS fix lost") or a new grid is said.

### Recorder

APP page 2, F2. You hear "Audio recorder window". Rec and Play take two presses ("Ready to play name, press again to start"). Turn the MFK through the recordings. There are Rename and Delete keys ("Deleted name").

### Voice and CW messages

The MSG key opens them.

- **Page 1:** Send, Beacon and Beacon Period. Send and Beacon take two presses ("Ready to send name, press again to start").
- **Page 2:** for voice messages, Rec, Rename, Delete and Play. For CW messages, New, Edit and Delete.

"Send stopped", "Beacon stopped" and "Beacon period 30 seconds" are said.

### QTH and Callsign

APP page 2, F3 and F4. You hear "QTH window" and "Callsign window". Type on the keyboard. You hear "QTH grid saved" or "Incorrect QTH Grid", and "Callsign VE3XYZ".

### Wi-Fi

APP page 3, F2. You hear "Wi-Fi window", whether it is connected, and its address: "Wi-Fi window, connected, I P address 192 dot 168 dot 1 dot 40". Then, with "Read function keys" on, the keys.

The keys: F1 Wi-Fi on or off, F2 Scan, F3 Connect (Disconnect when connected), F4 Change password and F5 Delete. F3 to F5 only work once a network is picked with the MFK, and say "Not available now" until then; F4 and F5 only for a network the radio already knows.

To join a network: F1 to turn Wi-Fi on if it's off, F2 to scan, turn the MFK to the network, F3 Connect, then type the password on the keyboard and press Enter.

Turning the MFK reads each network: "Home, known, connected, signal 80 percent, I P address 192.168.1.40". You also hear "Scanning for networks", "Scan complete, 5 networks found", "Enter password for Home", "Connecting to Home", "Wifi Connected, I P address ...", and "Incorrect password".

### Bluetooth

APP page 3, F3. It opens with a summary. It has three pages, and the Status key repeats the summary. Turning the MFK reads each device ("2 of 5"). Connections, pairing codes (digit by digit) and failures are said. With Bluetooth listening on, the speech goes to the headphones. To send only the speech to the headphones and keep the receiver on the speaker, use "Speech to Bluetooth headphones" in Settings, Voice instead.

### JS8

APP page 3, F4. You hear "J S 8 window" and the frequency. F1 goes through six pages ("J S 8 page 1" to "page 6").

- **Received messages** are read as they arrive. One for you is said at once: "For you: ...". Heartbeats and SNR reports are kept for Read decoded but not read aloud.
- **The message list.** Turning the MFK reads each row, with the SNR and audio offset, and your own rows as "You sent: ...".
- **Menus** say their title, then the item and "2 of 5".
- **Compose** says what to type and what is already there.
- **After sending:** "Sent" or "Transmit stopped".
- **Saved messages from a keyboard:** Alt 1 to Alt 0 send saved messages 1 to 10 (Query, Saved messages), with the fill-ins done: "Sending saved message 1: T N X 7 3 G L". One that needs a station says "Select a station first"; an empty one says so. While you are writing a message, finish or cancel it first.

### WeFax

APP page 3, F5. You hear "WeFax window". It has four pages ("WeFax page 1" to "page 4"). The decoder's messages are read: "Awaiting WEFAX header", "Fax started", "Fax saved". During a fax you hear the lines received every 300 lines. Speak here gives what it is doing and the lines so far. The lists (stations, the fax browser) read the row and "3 of 12". With WeFax open, the hand-mic UP and DOWN go through its stations, and V/M opens its stations list. The Info key (page 4) reads WeFax's help a part at a time (see SSTV).

### SSTV

APP page 4, F2. You hear "SSTV window". It has three pages ("S S T V page 1" to "page 3"). You hear:
- The status line as it changes: "SSTV Autodecoder is running. Awaiting signal...".
- The mode detected: "SSTV mode detected: Martin M1".
- Progress at 25, 50 and 75 percent.
- "End of SSTV picture detected" or "Decoding failed".

The picture lists read the row and "3 of 12".

The Info key (page 3) opens SSTV's help. It starts reading the first part: "SSTV info. Turn the knob for each part. Part 1 of 9...". Turn the MFK for the next or previous part. Press the MFK or VOL to close it.

### Channels

APP page 4, F3, or the hand-mic V/M. You hear "Channels window" and the selected channel: "40m net, 7. 0 75, L S B, 3 of 12". With none saved, you hear "No channels. Add saves the frequency you are on".

- **Moving:** the MFK moves one channel, and the VOL knob ten.
- **Choosing:** press the MFK to tune to the channel and close the window ("Channel 40m net").
- **Keys:** Close, Add ("Channel added"), Delete ("Channel deleted"), Edit (rename with the keyboard, "Channel saved"), and Drag.
- **Reordering:** Drag gives "Drag channel". Turn to move the channel ("Moving 40m net, 4 of 12"). Press Drop to finish ("Channel moved").

### Winlink

APP page 6, F2, in test builds that carry the modems and Pat. It opens with "Winlink window. Stopped. Press Start." You read and write mail on Pat's web page, from a phone or computer on the same Wi-Fi.

There are four modems (page 2, F4). Both ends of a link need the same one, so pick a gateway that lists yours:
- **VARA:** the xara modem, which speaks VARA HF. It reaches the many VARA gateways. Its author withdrew it in November 2026, so this is its last version, 0.1.0.
- **Mercury:** an open-source modem from Rhizomatica. Only gateways that run Mercury answer. They're listed as VARA gateways, and their sysops often add the service code MERCURY to say so.
- **ARDOP:** the open ARDOP protocol (ardopcf). Many gateways offer it. Bandwidths 500, 1000 and 2000. The newer ARDOP-Burst isn't here: so far it's only in Winlink's Windows programs.
- **Data2G:** experimental, and only in the Data2G test builds. An open-source modem by Andrew Rodland, version 1.0.0. Both stations need version 1. Few gateways run it so far. Bandwidths 500 and 2300. The X6100 is slower than the computers it's made for, so the radio uses its settings for slow machines and tells the other station that a reply can take up to 3 seconds. Mail may still go slowly, with repeats.

- **F1** is the page key: "Winlink page 1" and "page 2".
- **F2 Start or Stop.** Start sets USB digital and at most 5 watts. Your callsign must be set first. Pat runs only while started.
- **F3** sets the bandwidth: 500, 2300 or 2750 (ARDOP: 500, 1000 or 2000. Data2G: 500 or 2300).
- **F4 Network** is off each time the window opens. When on, and Winlink is started (F2), Pat's page is at the radio's address, port 8080, and the window says the address. If Winlink stops, so does the page: "refused to connect" in the browser. **Anyone on that network can then use your Winlink account and key your radio**, so use it only on your own network. Other programs on the network can also use the modem itself, one at a time, on its usual port (8300, ARDOP 8515). With Mercury, ARDOP and Data2G only Pat keys the radio, so such a program can't transmit.
- **F5 Status:** also the MFK press, and Speak here.
- **Page 2:** F2 TX level, F3 speeds "Registered" or "Free" (VARA only), and F4 Modem: VARA, Mercury, ARDOP or Data2G. Each press says what the modem reaches.

To open Pat from a phone or computer:
1. Connect the radio to your Wi-Fi.
2. Open the Winlink window (APP page 6, F2).
3. Press F4. You hear "Network access on", then Pat's address and port. (If Pat is already running, it restarts itself with the new setting.)
4. Press F2 Start.
5. Press F5 Status to hear it again: "Pat's web page is at 192 dot 168 dot 1 dot 40, port 8080". In the browser, type the address with the port after a colon: http://192.168.1.40:8080

Pat stops when you press Stop or close the window, so leave the Winlink window open while you use it.

You hear "Calling VE3XYZ", "Connected to VE3XYZ" and "Disconnected". Turning the MFK reads recent events, newest first. If the modem stops by itself, you hear which one and its last words, for example "Mercury stopped, exit code 1. Its last words: ...".

### PSK31 and Olivia

PSK31 is APP page 4, F5. Olivia is APP page 5, F2. Both are for typing back and forth, and they work the same way. You hear the window's name, the band and the frequency: "P S K 31 window. 20 meters, 14. 0 70".

- **Received text** is read as it comes, a phrase at a time. Olivia is slow, 3 to 5 characters every second or two, so it is read a few words at a time. Olivia prints nothing until it has found a signal, which takes some 8 seconds: you hear "Signal locked".
- **PSK31 makes letters out of noise.** Text is read aloud only while there is a signal on your frequency. The squelch (Menu) stops the noise altogether: 3 or 4 is a good start.
- **Tuning:** the main knob moves you across the audio, and says where it stops: "1203 hertz". In PSK31 it then jumps onto the nearest signal: "Signal at 1207 hertz". Speak signals lists the PSK31 signals there are. The MFK is the fine tuning.
- **F1 Next** (also a press of the MFK) sends what the contact needs now, and its label says which: CQ, Answer, Report, TNX, 73. While transmitting it is Stop.
- **F2 Send** opens the keyboard: "Olivia msg, edit".
- **F3 Macros** reads each macro with the text it would send. Press the MFK to send it.
- **F4 Status** starts the receiver afresh. For the status, use Speak here.
- **F5 Menu:** squelch, mode (Olivia), dial, band, the other station's call, report, the log. A row that says "press to change" changes in place: press, turn ("Mode, 16/500"), and press again ("Done").
- When a transmission ends you hear "Sent", or "Transmission stopped".

### JTTY

APP page 5, F3. You hear "J T T Y window", the band and the frequency. Each message is read when it is complete, with "For you" first if your call is in it.

- **The MFK** goes through the messages: the text, who it is from, the signal report and the audio frequency, and "worked before".
- A station that calls you is selected by itself: "Selected V E 3 X Y Z".
- **F1 Next** (also a press of the MFK) sends what the contact needs now. F2 replies to the selected station, F3 sends any text, F4 has the macros, and F5 the log, the serial number and Clear.
- **The main knob** sets where you transmit: "1500 hertz".
- "Sent" or "Transmission stopped" at the end.

### WSPR

APP page 4, F4. You hear "W S P R window", the band and the frequency. It has three key pages. FST4W is decoded too.

- Every two minutes you hear what came in: "12 spots, farthest V K 2 X Y Z, 15480 kilometers".
- **The MFK** reads the spots one at a time: call, grid, power, time, signal report.
- **F2 on page 1** sets how often you transmit, starting from off. F3 is the power. F2 is off again each time the window opens. A slot it could not transmit in says why: "TX skipped: no callsign".
- **The main knob** sets your transmit frequency: "Transmit on 1512 hertz".
- **Page 2** has the band keys and Show Map. On the map, the MFK goes through the stations with distance and bearing.
- **Page 3** switches WSPRnet on or off.

### NavTex

APP page 5, F4. It opens with the frequency and how many bulletins are saved: "NAVTEX window. 518.0 kilohertz, MF international (English). 5 bulletins".

- A new bulletin is announced: "New bulletin. M A 64, Navigational warning", and its first line.
- **The MFK** goes through the bulletins. Press it to open one. You hear its header and the first part of the text. Turn the MFK for the next or previous part, and press to go back.
- **F2 Mode** changes to SITOR B, where all text is read as it comes, and the MFK goes back through it a line at a time.
- **F5 Freq** opens the frequency list. The hand-mic V/M opens it too, and UP and DOWN step through it.
- **Scan** (page 2) goes through all the frequencies silently until it finds one: "Signal found on 8424.0 kilohertz".

### DSC

APP page 5, F5. These are the calls ships and coast stations make to each other: distress, urgency, safety and routine. It opens with the channel and the number of calls.

- A new call is announced with its kind, who called whom, and what for. A distress or urgency call cuts in on other speech and is explained in full. "Not verified" means the error check failed.
- **The MFK** goes through the calls. Press it to open one: what it means in plain words, then its details. Speak here goes on reading. In an open call the MFK moves to the next call.
- **F2 Freq** opens the channel list. The hand-mic V/M opens it too, and UP and DOWN step through it.

### Spoken commands

OpenVoiceCommand, from mainline. Press F2 on the hand microphone, wait for the beep, and say a command: "forty meters", "U S B", "power five watts", "settings", "open Olivia". The first press loads it: "Open Voice Command loading, a few seconds". It carries out one command and says what it did, or "not understood". Say "help" for examples. No command can make the radio transmit.

The radio stays silent while it listens, so it doesn't hear itself. Which microphone it uses is in Settings, Voice.

## The radio's web page

From a browser on the same network, open the radio's address (the Wi-Fi window says it). You can edit bands and digital-mode frequencies, and get files from the card. The test builds' pages are made to work with screen readers: real headings, labelled fields, and a skip link.

## Known limits

- **Speech can stop after ATU tuning or SWR Scan.** This is a fault in the radio's base firmware, not in this firmware. The radio keeps working, but speech is gone until a soft reset (hold LOCK), and sometimes a power cycle.
- **Speech can be cut short.** In digital modes, the next transmission can cut a message short. Use Speak here, or the app's Status key, to hear it again.
- **Some app windows from mainline** may still have parts that aren't spoken.
- **New and untried on the air:** the speech in PSK31, Olivia, JTTY, WSPR, NavTex, DSC and FT2 was written from the code and has not been used on a radio yet.

Feedback welcome: open an issue on the GitHub repository.
