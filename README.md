# bizhub-gdi: Mac driver for Konica Minolta bizhub 206 / 226 / 246

Print from a Mac to a Konica Minolta **bizhub 206, 226, or 246** that does not have the
optional IC-209 PCL controller.

Out of the box these copiers only understand Konica's own "GDI" print format, and Konica
only ships GDI drivers for Windows. A Mac, or any generic PCL or PostScript driver, sends
jobs the copier accepts and then silently throws away. This driver turns pages into the
copier's GDI format so it prints them.

It is a small native CUPS filter. No Windows, virtual machine, Docker, or Linux is needed.

## Do you need this?

You probably do if all of these are true:

- Your copier is a bizhub 206, 226, or 246 (or a rebadged Develop ineo 206/226/246).
- Printing from a Mac sends the job without errors, but **nothing comes out**.
- The copier's page counter does not change after you print. You can see it on the
  copier's web page at `http://<copier-ip>/` under Counter.
- The copier's web page lists no PCL controller. These copiers report themselves over SNMP
  as `Generic 20BW-5i`.

If your copier has the IC-209 card installed, it understands PCL and you do not need this
driver. Use a generic PCL driver instead.

## What works

| Feature | Status |
| --- | --- |
| bizhub 206 | Tested |
| bizhub 226, 246 | Should work (same Windows driver and format), not tested |
| Paper sizes A4, A3, A5, B5, Letter, Legal | A4 tested |
| 2-sided, long edge and short edge | Tested |
| Paper source: Auto | Tested |
| Paper source: Tray 1, Bypass | Sends Konica's commands, not tested |
| Resolution | 600 dpi, black and white |
| Macs | Apple silicon tested; Intel Macs should build and work the same way |

## Requirements

- macOS with the **Xcode Command Line Tools**. If you do not have them, run
  `xcode-select --install` in Terminal and follow the prompts.
- The copier connected to your network, with its IP address. You can find the address on
  the copier's configuration report, or ask whoever manages the copier.
- An administrator password for your Mac.

## Install

1. Download this repository: click **Code → Download ZIP** on GitHub and unzip it, or run
   `git clone https://github.com/timeswind/bizhub-gdi.git`.
2. Open Terminal in the downloaded folder.
3. Run the installer with your copier's IP address:

   ```sh
   ./install.sh 192.168.1.50
   ```

   macOS asks for your password to copy the driver into `/Library/Printers`.

The installer builds the driver, installs it, and adds a printer named
**"Konica Minolta bizhub (GDI)"** that sends jobs straight to the copier on port 9100.
To pick a different printer name, add it after the address:
`./install.sh 192.168.1.50 Office_Copier`.

## Use

Choose **Konica Minolta bizhub (GDI)** in any app's print dialog. Paper size, 2-sided
printing (Long-Edge or Short-Edge binding), and paper source are in the dialog's options.

From Terminal: `lp -d Konica_bizhub_GDI document.pdf`.

## Uninstall

```sh
./uninstall.sh
```

This removes the printer and the driver files. If you chose a custom printer name, pass it:
`./uninstall.sh Office_Copier`.

## Troubleshooting

**Nothing prints and the copier's counter does not change.** Check that your Mac can reach
the copier: `nc -z -G 3 <copier-ip> 9100` should report success. If it does but still
nothing prints, open a [GitHub issue](https://github.com/timeswind/bizhub-gdi/issues) with
your copier model.

**A VPN or proxy app is running (Surge, Clash, ClashX, Shadowrocket, and similar).** In
"enhanced", "TUN", or "global" modes these apps can capture traffic to local addresses and
even fake a successful connection, so jobs vanish. Exclude your local network from the
proxy. In Surge, for example, add a module with:

```ini
[General]
skip-proxy = %APPEND% 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16, *.local
tun-excluded-routes = %APPEND% 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16
```

**The copier's IP address changed.** Run `./install.sh <new-ip>` again. It replaces the
printer.

**Jobs are stuck in the queue.** Open **System Settings → Printers & Scanners**, select the
printer, and click **Printer Queue** to see errors. CUPS' log is at
`/var/log/cups/error_log`.

**"Printer drivers are deprecated" warning during install.** This is expected. Apple and
CUPS have deprecated PPD-based drivers, but current macOS versions still support them. A
future macOS may stop loading them.

## How it works

macOS renders each page into a 600 dpi black-and-white image using its own print system.
The `bizhub-gdi` filter compresses that image with JBIG and wraps it in the PJL commands
the copier expects, then CUPS sends the job to the copier on port 9100.

The job format was worked out from the behaviour of Konica's Windows GDI driver and checked
against a real bizhub 206. [docs/FORMAT.md](docs/FORMAT.md) describes it in detail, which
may help people writing drivers for other platforms or related models.

| File | Purpose |
| --- | --- |
| `bizhub-gdi.c` | The CUPS filter: raster in, GDI job out |
| `bizhub206-gdi.ppd` | Printer description: paper sizes, 2-sided, trays, 600 dpi 1-bit output |
| `vendor/jbigkit/` | JBIG encoder from [jbigkit 2.1](https://www.cl.cam.ac.uk/~mgk25/jbigkit/) |
| `install.sh`, `uninstall.sh`, `Makefile` | Build, install, and removal |

The filter only uses standard CUPS APIs, so it may also build on Linux with the CUPS
development headers (`libcups2-dev` on Debian/Ubuntu), with the filter path in the PPD
changed to match. This has not been tested.

## Disclaimer

This project is not affiliated with or endorsed by Konica Minolta. "Konica Minolta" and
"bizhub" are trademarks of their owners. It contains no Konica Minolta code. It was written
for interoperability, so that hardware people own can be used from a Mac. Use it at your
own risk.

## License

GNU General Public License, version 2 or later. See [LICENSE](LICENSE). The vendored jbigkit
files are by Markus Kuhn under the same license.
