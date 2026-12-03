# COASTLINE

COASTLINE turns the M-VAVE FM-1 into four West Coast mono voices, played by eight polymetric step-sequencer lanes,
with a patch matrix and live Perform and Macro pages. Each voice is inspired by the Make Noise 0-Coast's signal path.

![COASTLINE's OSC page](manual/img/screen-osc.png "COASTLINE on the FM-1's screen")

This is version {{VERSION}}, a development build. You install it at your own risk, and the installer can put M-VAVE's
own firmware back.

- [Try it in the browser](emu/). It runs the same code as the FM-1, so you don't need one.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains what this build has.
- [Projects and presets](projects/): keep the FM-1's projects and voice presets as files on your computer, and send
  them back, over USB from Chrome or Edge.
- [Download {{PKG}}](firmware/{{PKG}}) to use the command-line installer: `python3 tools/fm1_install.py {{PKG}}`.
- The source is under MPL-2.0. It's built on fm1-base and felucca-bsp, which come from Felucca by Leo Kuroshita,
  Hügelton Instruments.

M-VAVE and FM-1 are trademarks of their owners. Make Noise and 0-Coast are trademarks of Make Noise. COASTLINE is not
affiliated with either.
