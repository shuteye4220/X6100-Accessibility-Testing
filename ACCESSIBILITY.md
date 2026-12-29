# Accessibility fork

Experimental branch adding spoken feedback (screen-reader style) to the X6100 GUI, for use with the radio's own text-to-speech. Built and tested by a blind ham using JAWS conventions as a guide, not a sighted assumption of what "should" be spoken.

For a step-by-step guide to the whole radio by ear, see [GUIDE.md](GUIDE.md).

## How to try it

Flash the image from [Releases](https://github.com/Jimr9/X6100-Accessibility-Testing/releases) the same way as upstream (see main README). Speech is on from the first start (Voice mode: Always), and once the radio has started it says "Radio ready" and the frequency and mode - a silent start means something is wrong. Voice mode can be set to LCD (only with the screen off) or Off in Settings > Voice, or by long-pressing DFN.

## One thing worth knowing before you start

A few actions - starting a **recording**, **sending** a saved message, **beaconing**, **playing back** a recording, and **Bluetooth headset PTT** - use a two-step "arm" pattern instead of doing the thing on the first press:

1. First press: announces what it's about to do ("Ready to record, press again to start") and waits.
2. Second press: does it, silently.

This is deliberate, not a bug - speaking at the exact instant those actions start was found to interfere with the radio's own audio hardware. If you press once and nothing seems to happen yet, that's normal - press again.

Menus and settings are otherwise navigated with the same knob used for everything else; turning it while a list has only one entry (or none) still reads that entry.

## Readouts on demand

These can be put on any long-press key (GEN, APP, KEY, MSG, DFN, DFL) or hand-mic F1/F2 key, in Settings > Interface. They speak even with Voice mode off, since they were asked for. Out of the box, a long press of KEY is Speak status.

- **Speak status**: VFO, band, frequency, mode, filter width, power, and split or frequency lock when on; then the indicator row - AGC, and preamp, attenuator, NR, NB, notch, tuner, RIT/XIT with offsets and Wi-Fi when on - and the other VFO's frequency. ("Radio ready" at start-up says only the first part.)
- **Speak meters**: S-meter; in CW with CW peak on, how far the received tone is from your key tone ("50 hertz above your tone"); and the power, SWR and ALC of your last transmission.
- **Speak keys**: the current page's name and what each function key does - handy in windows such as Settings or FT8.
- **Read decoded**: the last few hundred characters received by the RTTY or CW decoder, or in an app that shows text (JS8, Olivia, PSK31, JTTY, NAVTEX).
- **Speak time**: the radio's clock and date.
- **Speak signals**: the three strongest signals in the spectrum shown, each with its frequency, how far from the frequency you are on, and how far over the noise ("1.2 kilohertz above, 22 decibels over the noise"); the spectrum's peak hold counts, so a voice between words is found. Zoom the spectrum in for detail.
- **Speak memory**: how much memory is free, how much this program uses, and swap: how much is used, and in zram (compressed swap in memory) what it takes once compressed. Handy for seeing how a new app such as JS8 fares.
- **Speak here**: whatever matters where you are, so one key does for most things. In the FT8 window, the selected message; in the GPS window, the summary; in any other window (Settings, Wi-Fi...), the item you are on and its value; with RTTY or the CW decoder showing, the last text received; anywhere else, the status.

## Also spoken

- **Frequencies** keep their leading zeros, so 14.005 MHz is "14. 0 0 5", not "14. 5".
- **Bands**: the band keys say the band and frequency ("40 meters CW, 7. 0 30"); tuning into another band, or out of band, says so.
- **Key pages** say what F2-F5 do after the page name (Settings > Voice > Read function keys).
- **Pop-up messages** that had no announcement of their own ("Wrong WiFi password", "Nothing to load for memory 3", ...), except while transmitting (Settings > Voice > Speak pop-up messages).
- **Decoded text**: RTTY is read aloud as it comes in, in phrases, with callsigns and abbreviations spelled out ("C Q D E V E 3 X Y Z K"). Settings > Voice > Read decoded text: Off, Text modes (not the CW decoder, which you hear yourself), or All.
- **Channels window** (APP page 4, or the hand-mic V/M): on opening and as you move, the selected channel - "40m net, 7. 0 75, L S B, 3 of 12" - and "Moving ..." while dragging one; Speak here repeats it.
- **Broadcast info** (hand-mic GENE): the station, "2 of 3" when there are more, the frequency, hours, language and target; "No station scheduled"; and Save as channel (NW), "Channel saved, ...".
- **App key pages** (JS8, SSTV, WeFax) say their names, as FT8's do.
- **Info windows** (WeFax and SSTV's Info key): read a part at a time - "Part 2 of 9", the heading and its text - the knob moving between parts.
- **Battery info**: battery voltage and percentage, and whether external power is there, its voltage, and charging.
- **GPS window**: a summary on opening (fix, grid, satellites, UTC time), the grid in phonetics; Summary, Grid, Position, Time and Sats keys; the multi-function knob reads one row at a time and its press repeats the summary; a gained or lost fix, or a new grid, is announced.

## With a keyboard (USB or Bluetooth)

Screen-reader keys, NVDA/JAWS style, while Voice mode is on. The **voice key** is **Caps Lock** or **Insert**: hold it and press one of the keys below. These combinations never reach the radio. Double-tap Caps Lock for a real caps lock. Tap **Control** on its own to stop speech.

Reading received text (RTTY, and the text modes to come) with a review cursor - it starts on the newest line:

- **Voice key + Left / Right**: previous / next character
- **Voice key + Control + Left / Right**: previous / next word
- **Voice key + Up / Down**: previous / next line
- **Voice key + Home / End**: first / newest line
- **Voice key + C / W / L**: current character / word / line
- **Voice key + Enter**: read from the cursor to the end
- **Voice key + R**: the last text received

Readouts and settings:

- **Voice key + Space**: speak here (as above)
- **Voice key + S / M / T / B / U / G / K**: status, meters, time, battery, memory, signals, function keys
- **Voice key + E**: typing echo - off, characters, words, characters and words
- **Voice key + A**: reading received text aloud - off, text modes, all including CW
- **Voice key + H**: these keys

Typing into a text field (callsign, QTH, CW messages, Wi-Fi password, and the text modes' compose boxes to come) is echoed as set in Settings > Voice > Typing echo (characters by default). The arrows, Home, End, Backspace and Delete say the character you land on or delete.

## JS8

APP, page 3, **JS8** (from mainline). Spoken:

- On opening: "J S 8 window" and the frequency.
- **Received messages** are read as they arrive, as for RTTY (Settings > Voice > Read decoded text); a message **for you** is said at once, "For you: ...". Heartbeats and SNR reports are not read aloud, but are kept with the rest for **Read decoded** and the keyboard's review keys (voice key + arrows).
- Turning the knob over the message list reads each row: the message, its SNR and audio frequency ("unsure" for a low-confidence decode); your own rows as "You sent: ...". In the Stations view, the station's row.
- Lists (Query, Saved messages) read the item you land on; the pop-up menus say their title, the item and "2 of 5".
- **Compose** says what to type and what is already there; typing is echoed as in any text field.
- After a transmission: "Sent" or "Transmit stopped". **Nothing is spoken while JS8 (or any digital mode) transmits** - speech would go out on the air.
- **Speak here** (and its key): the status line - auto modes, heartbeat, new messages, frequency, UTC, time drift, messages heard - and the selected station.
- Keys whose action has no speech of their own say their label after the press, so a toggle says its new state.

## WeFax and SSTV (pictures)

APP, pages 3 and 4 (from mainline). There's nothing to read in a picture, so these say what is happening:

- Their messages are read as they pop up: "Awaiting WEFAX header", "Fax started", "Fax saved", "SSTV mode detected: Martin M1", "End of SSTV picture detected", "Decoding failed"...
- **SSTV** also says its status line when it changes ("SSTV Autodecoder is running. Awaiting signal...", "Transmitting Martin M1...") and the picture's progress at 25, 50 and 75 percent.
- **WeFax** says the lines received every 300 lines of a fax.
- **Speak here**: SSTV, the status line and progress; WeFax, what the decoder is doing (waiting for a fax, receiving, manual, stopped) and the lines so far.
- Their lists (saved pictures and faxes, stations, TX pictures) read the row you land on and "3 of 12"; a key whose action shows a message has the message read, not its label.

## The other digital modes (from mainline)

PSK31, Olivia, JTTY, WSPR (with FST4W), NAVTEX, DSC, and FT2 in the FT8 window. How each is used by ear is in [GUIDE.md](GUIDE.md). In common:

- Each opens with its name, band and frequency, in one announcement with its keys.
- Received text is read in phrases (PSK31, Olivia), a message when it is complete (JTTY), a summary per slot (WSPR), or an announcement per bulletin or call (NAVTEX, DSC), whose text is then read a part at a time.
- The end of a transmission: "Sent", or "Transmission stopped".
- **Speak here** gives each one's status. **Speak signals** in PSK31 lists the signals in its own waterfall.
- The maps (FT8, WSPR) read the station the knob is on, with distance and bearing.

**Nothing is spoken on the air.** Every transmission through the modem, whichever app makes it, holds speech (`radio_set_modem()`), as FT8's and Winlink's already did. Before this, SSTV's did not. Text received up to then is read afterwards.

**OpenVoiceCommand**, mainline's spoken commands, answers through the same speech. The radio stays silent while it listens (`voice_pause()`), or it would hear itself.

## Winlink (VARA HF)

APP, page 6, **Winlink** (or a long-press key set to "APP Winlink"). Test builds carry the two programs it runs: **xara**, a VARA HF compatible modem, and **Pat**, the Winlink client. Firmware without them says so when you press Start.

You use Winlink from Pat's web page, on a phone or computer on the same Wi-Fi: send and read mail, pick a gateway and connect. The radio's window runs the programs and tells you what is happening.

- **F1 Start / Stop.** Start sets USB digital, a filter for the bandwidth and at most 5 W (as FT8 does), and says the status. Your call sign must be set (APP, Callsign); your grid (QTH) is passed on too. Closing the window stops everything and puts the radio back as it was.
- **F2 Bandwidth:** 500, 2300 or 2750 Hz.
- **F3 Network: Off / On.** Off each time the window opens. Off, only the radio itself can reach Pat and the modem. On, Pat's web page is at the radio's address, port 8080 - the window says the address - and the modem's ports 8300 and 8301 are open too, for Winlink programs on a computer. **Anyone on that network can then use them: send mail as you, read your mail and Pat's settings (your Winlink password among them), and make the radio transmit.** Use it on your own network, and turn it off after.
- **F4 Status** (also the knob's press, and Speak here): running or not, connected station and speed, bandwidth, network access and the web address.
- Page 2: **TX level** (-30 to 0 dB, the modem's drive - watch ALC with Speak meters) and **Speeds: Registered / Free** (registered speeds need a VARA HF licence).
- Turning the knob reads the window's recent events, newest first.

Spoken as they happen: "Calling VE3XYZ", "Connected to VE3XYZ" (or "VE3XYZ connected" for a call to you), "Disconnected", and the modem or Pat stopping. **Nothing is spoken while the modem transmits** - speech would go out on the air - so a message can be cut short by the next transmission; Status says it again.

Pat listens for calls too: peer-to-peer messages from other stations arrive while the window runs. Its files - settings, mailbox, log - are in `/mnt/winlink` on the card. Set your Winlink password on Pat's web page before connecting to a gateway, or Pat offers an over-the-air account activation.

### Data2G

The `data2g-build` and `data2g-espeak-build` branches make images with a fourth modem, [Data2G](https://github.com/arodland/Data2G) 1.0.0 (Artistic License 2.0), as `/usr/bin/data2g-host`, without its rig control. It is a modified version: `.github/data2g/slow-station.patch` adds `--t-turn`, the time this station may take to reply, which Data2G already tells the other station but fixes at 1 second. The window starts it with 3 seconds and its author's settings for slow computers.

## Making a new app speak

Mainline keeps adding apps. Pieces that cover them with little or no code:

- Pop-ups (`msg_*_text_fmt`) are spoken already, unless the same action speaks.
- Received text: anything shown in the decoder panel (`panel_add_text`) is read aloud already, and can be reviewed from a keyboard. An app with its own text window calls `voice_decoder_add(text, false)` from the UI thread.
- A compose box that is an `lv_textarea` gets typing echo, and the arrows and deletion spoken, with no code.
- Function keys are read out by "Speak keys" and on page load, from their labels.
- `digi_voice.h` has what the digital windows share: the opening, the band, the audio frequency under the knob, the end of a transmission, and a reader for long texts.
- Keying through `radio_set_modem()` keeps speech off the air with no code.
- A pop-up that changes by itself, faster than it can be said, is made with `msg_update_text_quiet_fmt()`.
- `voice_say_requested()` speaks a readout asked for by a key, even with Voice mode off.
- `voice_text.h` makes values speakable: frequencies, bands, labels, S-meter, grid squares, coordinates, decoded text.
- New key actions for voice go in the 200+ range of `press_action_t`, out of the way of mainline's.

## Known limitations

- **SWR Scan and ATU tuning**: starting/stopping an SWR scan, or hearing the result after an auto-tune, can occasionally wedge the speech engine entirely (radio keeps working, RX audio is fine, but no more speech until a soft reset - hold LOCK; SWR Scan's version has needed a full power cycle, ATU's has recovered with just the LOCK-hold). Confirmed as of 2026-08-26 this is a BASE firmware issue, not a bug in this fork or the GUI app: per gdyuldin, BASE mixes several audio sources (handset mic, internal mic, USB soundcard, and the Linux/GUI side) into one output, and after ATU (and possibly SWR Scan) runs, BASE stops feeding the Linux-side input into that mix - so nothing the app plays can be heard, even though PulseAudio/ALSA both report a fully healthy stream the whole time. No GUI-side fix eliminates the wedge itself; gdyuldin has a patched BASE firmware that aims to fix this, at least for the ATU case; the latest public BASE patch release (r13, 2026-09-30) does not mention it, so treat it as still unfixed. Both the ATU key and the SWR Scan Run button use a press-once-to-arm, press-again-to-act pattern (results, when there are any to report, are read out on the next idle press after stopping) - this doesn't fix the underlying wedge, but keeps the hazardous hardware toggle and the announcement further apart, which live testing suggests is somewhat more reliable in practice. Avoid relying on SWR Scan or ATU auto-tune with voice on for now.
- **Bluetooth window** (APP menu, new upstream in this build): opens with a spoken summary; the Status button (page 3) repeats it. Turning the knob reads each device with its position ("2 of 5"). Connections, scan results, pairing codes (digit by digit) and failures are spoken as they happen. When Bluetooth listening is on, speech goes to the Bluetooth headphones instead of the radio's speaker, and goes on while transmitting, since it never reaches the radio's audio. With listening off, nothing is spoken while the headset PTT transmits (it would go out on the air), unless Speech to Bluetooth is on.
- **Speech to Bluetooth** (Settings > Voice, last item, off by default): with Bluetooth headphones connected, all speech goes only to them - the radio's speaker or its headphone jack keeps the receiver - and so goes on while transmitting (digital modes, voice messages, headset PTT, Winlink) and recording. Without headphones it is as before. voice_bt.c looks for them every 3 s while it is on; a stream that fails to open (headphones just gone) is said through the radio instead, if that is allowed then.
- **FT8 / band-switching deadlock**: RESOLVED as of upstream v0.34.2 (gdyuldin's parameter/Subject redesign, see [issue #261](https://github.com/gdyuldin/x6100_gui/issues/261)). No longer an issue on current builds.

Builds up to the upstream v0.34.2 merge were live-tested on real hardware. The merge onto mainline after 1.3.0, and the speech in its new digital modes, are not live-tested yet. Feedback welcome.
