# Upstreaming the Tele Radio T20 protocol

This adds the Tele Radio T20 fixed code protocol to the stock Sub-GHz Read,
Saved, and Send screens. It uses the stock FM12K preset. The encoder follows
the other static encoders: `Repeat` counts whole frames (default 10), and Send
stops when the button is released. Transmission stays behind the stock
hardware-frequency and regional permission checks.

The radio stays in TX after the last level of a waveform until something stops
it. With OOK that last level is silence, but with 2-FSK the carrier stays on.
Stock Send asks for 200 frames, about 10 s of T20, so holding Send longer, or a
send from the mobile app, which is never stopped, would leave a bare carrier
on. subghz_tx_completion.patch makes the Transmitter and RPC scenes stop TX
once the waveform has been sent. It applies to every protocol, not only T20.

## Prepare the branch

1. Start from official flipperzero-firmware dev. The patches were generated
   against dev commit be4fb60ebd1a37e6c7217093f7038694196e1723.
2. Copy tele_radio_t20.c and tele_radio_t20.h to lib/subghz/protocols/.
   The firmware build already includes protocol C files from that directory.
3. Apply protocol_items.patch to register the protocol. Apply
   subghz_tests.patch to add the RAW decode, saved-key load, encoder
   round-trip, and repeat tests. Apply subghz_tx_completion.patch to stop
   TX once the waveform has been sent.
   The RAW test asserts all three decoded frames from the synthetic data.
   The load test asserts the protocol name, 869.85 MHz, the FM12K preset,
   and the key value of the saved file. The encoder round-trip decodes the
   default 10 frames back to the saved key. The repeat test checks that
   `Repeat` gives that many whole frames, that stop cancels output, and that
   zero repeats give no output.
4. Copy test/fixtures/sample_raw.sub from the app repository to
   applications/debug/unit_tests/resources/unit_tests/subghz/tele_radio_t20_raw.sub
   in the firmware checkout. Copy upstream/fixtures/tele_radio_t20_sample.sub
   into that same directory with its original filename. The host suite
   exports a selected key through the app's real export path and requires
   the output to be byte-identical to that key, so the two sides cannot
   drift apart.
5. Build with `./fbt FIRMWARE_APP_SET=unit_tests updater_package`. After
   installing the firmware and its SD card resources, run
   `unit_tests test_subghz` on a Flipper. In Sub-GHz, verify Read, Save,
   reopen, and Send at 869.85 MHz with FM12K where the regional profile
   permits transmission, and Read/Save/reopen at 433.92 MHz. Use the stock
   `setting_user` frequency list if 869.85 MHz is missing from the menu.
6. With an SDR or a second receiver, hold Send past the end of the 200
   frames and check that the carrier drops within about 100 ms of the last
   frame. Do the same for a send from the mobile app. Release before the
   end and check that the carrier drops at once.
