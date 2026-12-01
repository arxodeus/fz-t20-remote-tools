# Upstreaming the Tele Radio T20 receiver

The first firmware PR adds the T20 decoder to the stock Sub-GHz Read and
Saved screens. Use stock FM12K and keep the encoder for a separate review.

## Prepare the receive-only patch

1. Start from official flipperzero-firmware dev. The patches were generated
   against dev commit be4fb60ebd1a37e6c7217093f7038694196e1723.
2. Copy tele_radio_t20_decoder.c and tele_radio_t20_decoder.h to
   lib/subghz/protocols/. The firmware build already includes protocol C files
   from that directory.
3. Apply protocol_items.patch to register the decoder. Apply
   subghz_tests.patch to add RAW decode and saved-key load tests.
4. Copy test/fixtures/sample_raw.sub from the app repository to
   applications/debug/unit_tests/resources/unit_tests/subghz/tele_radio_t20_raw.sub
   in the firmware checkout. Copy upstream/fixtures/tele_radio_t20_sample.sub
   into that same directory with its original filename.
5. Build with `./fbt FIRMWARE_APP_SET=unit_tests updater_package`. After
   installing the firmware and its SD card resources, run
   `unit_tests test_subghz` on a Flipper. In Sub-GHz, verify Read, Save,
   and reopen at 869.85 MHz with FM12K. Use the stock `setting_user`
   frequency list if 869.85 MHz is missing from the menu.
6. Use PR_BODY.md for the receive-only submission. Update the verification
   results after the device checks and confirm the proposed serialized
   protocol name with maintainers.

## Separate Send proposal

tele_radio_t20_encoder.c contains the existing encoder prototype. A
follow-up proposal should identify the exact transmitter and receiver
models validated on a bench, cover cancellation and repeat limits in tests,
and verify that stock firmware rejects transmission where the regional
profile disallows it. Keep the stock hardware-frequency and regional
permission checks in force. Native 433.92 MHz T20 operation still needs a
matching hardware test. Any request for official 869.85 MHz transmit
permission belongs in a separate regional-policy discussion with Flipper
Devices.
