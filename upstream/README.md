# Upstreaming the Tele Radio T20 protocol

This adds the T20 decoder and encoder to the stock Sub-GHz Read,
Saved, and Send screens. Uses stock FM12K. Transmission stays behind the
stock hardware-frequency and regional permission checks.

## Prepare the patch

1. Start from official flipperzero-firmware dev. The patches were generated
   against dev commit be4fb60ebd1a37e6c7217093f7038694196e1723.
2. Copy tele_radio_t20_decoder.c, tele_radio_t20_decoder.h,
   tele_radio_t20_encoder.c, and tele_radio_t20_encoder.h to
   lib/subghz/protocols/. The firmware build already includes protocol C files
   from that directory.
3. Apply protocol_items.patch to register the protocol (decoder plus
   encoder, with the Send flag). Apply subghz_tx_completion.patch to return
   the radio to idle on the first app tick after T20 output completes.
   Apply subghz_tests.patch to add the RAW decode, saved-key load, encoder
   round-trip, and output limit tests.
   The RAW test asserts all three decoded frames from the synthetic data,
   the load test asserts the protocol name, 869.85 MHz,
   the FM12K preset, and the key value of the saved file. The encoder
   round-trip passes timings directly to the decoder in memory.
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
