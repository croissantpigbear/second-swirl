Licences
========

Second Swirl is built on two earlier projects and some libraries. Their terms still apply to the parts that came from them.

Receiver
  MapleSyrup by Soopahfly (https://github.com/Soopahfly/MapleSyrup), MIT licence. The receiver firmware started as
  MapleSyrup. Its repository states MIT in its README but has no LICENSE file, so the MIT text is in
  Receiver/Source/LICENSE-MapleSyrup.txt.
  The Maple bus PIO programs (src/maple/maple_rx.pio, maple_tx.pio) come from Dreamwave (below).

Mirror
  Dreamwave by Colin Luoma, licence in "Dreamwave LICENSE.txt" (also Mirror/LICENSE.txt and Mirror/Source/LICENSE).
  It must stay with the mirror's firmware and source. Note its clause 4: use, changes and sharing are for personal
  benefit only, not commercial use or monetary gain. That applies to the Second Swirl mirror too.

Both
  The colour screen's text uses JetBrains Mono, SIL Open Font License 1.1 ("JetBrains Mono OFL.txt").
  Fetched or bundled at build time, under their own licences: Raspberry Pi Pico SDK, BTstack (as shipped with the Pico
  SDK for the Pico W), Bluepad32 4.2.0 (receiver), no-OS-FatFS-SD-SDIO-SPI-RPi-Pico v3.6.2 (receiver).
