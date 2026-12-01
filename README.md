# T20 Remote Tools

Flipper Zero FAP to record, save and replay Tele Radio T20 compatible fixed code remotes.
This is only tested with the T20 869 MHz remote. The app also offers 433 MHz since it should 
be the same, but it is currently unverified. If you have a T20 compatible remote on the 433 MHz
band please let me know if it works for you. The discovery and initial python implementation 
work was done by hand, then the LLM models ChatGPT/Claude/Vibe were used for the Flipper Zero 
development. All code is human reviewed.

## What it does

- **Record** at the selected band using the firmware's FM12K preset,
  decodes the frames (8N1 framing + CRC-16/KERMIT), shows the captured ID and
  button, and saves the key to `/ext/apps_data/t20_remote_tools/keys/`.
- **Replay** from the button list. OK sends the highlighted button. A short press
  sends the configured number of frames, and holding OK keeps sending until you release.

## How it works

- 433.92 or 869.85 MHz 2-FSK. Bit cell 423 us. Frame = 12 idle HIGH cells + 11 bytes x 10 cells
  (8N1, start `0`, 8 data bits LSB-first, stop `1`) = 122 cells ~ 51.6 ms.
- Bytes sent `FF FF | ID0 ID1 ID2 | 00 00 | BTN | 00 | CRC_HI CRC_LO`.
  CRC-16/KERMIT over `ID0 ID1 ID2 00 00 BTN 00`, big-endian on the wire.
  Fixed 24-bit code, buttons one-hot `01/02/04`.

## Build

```sh
pip install ufbt
ufbt
./test/run_tests.sh
```

`application.fam` must be at the repo root.

The test suite also decodes a bundled synthetic RAW fixture
(`test/fixtures/sample_raw.sub`, jittered frame timings, identifying data
replaced). To check another capture, pass it explicitly:
`./test/run_tests.sh /path/to/capture.sub`. The test prints the number of valid
frames and exits with an error if it cannot decode any.

## Install / use

Copy `t20_remote_tools.fap` to `/ext/apps/Sub-GHz/` on the SD card. Record to 
capture a remote, then pick the remote ID and the button and press OK to 
send.

Stock firmware declines transmission at 869.85 MHz, recording still works.

## License

[EUPL-1.2](LICENSE)
