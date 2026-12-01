# Add the TeleRadioT20 Sub-GHz decoder

## What this adds

Add receive-only decoding for supported Tele Radio T20 remotes to stock
Sub-GHz Read and Saved. Reuse stock FM12K. The app has recorded data from
a T20 at 869.85 MHz using FM12K. The 433.92 MHz variant remains unverified.

## Verification

- Built official firmware dev with the decoder registered. The Sub-GHz
  test plugin and SD card resources also built successfully.
- Added native tests for decoding synthetic RAW timings and loading a
  saved key.
- On-device Read, Save, and reopen at 869.85 MHz and opening a FAP-exported
  key in stock Sub-GHz are pending.

## Naming

The proposed serialized name is TeleRadioT20. Please confirm the name
before we treat it as stable in saved files.

## AI usage disclosure

Partially AI assisted. ChatGPT, Claude, and Vibe assisted with parts of the
Flipper port, receive-only integration, test preparation, and documentation.
The [app source](https://github.com/arxodeus/fz-t20-remote-tools) is licensed under EUPL-1.2.
