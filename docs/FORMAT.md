# bizhub 206/226/246 GDI job format

These copiers, without the IC-209 PCL controller, accept print jobs as PJL commands
wrapped around a JBIG-compressed 1-bit image of each page. Jobs in any other format (PCL 5,
PCL XL, PostScript, plain text) are accepted on the network and silently discarded.

The format below was read from Konica Minolta's Windows GDI driver 2.0.1
(`ARGo.dll` writes the PJL, `ARGe.dll` holds the JBIG encoder; the driver was made by
Teco Image Systems) and confirmed by printing on a bizhub 206. Jobs go to TCP port 9100.

## Job structure

Every PJL line ends with `\r\n`. `<ESC>` is byte `0x1B`.

```text
<ESC>%-12345X@PJL
@PJL SET DRIVERTYPE=GDI
@PJL SET COMPRESS=JBIG
@PJL SET USERNAME=<name>
@PJL SET HOLD=OFF
  -- for each page --
@PJL SET MEDIATYPE=PLAIN
@PJL SET MEDIASOURCE=AUTO
@PJL SET PAGESTATUS=START
@PJL SET ORIENTATION=PORTRAIT
@PJL SET COPIES=1
@PJL SET QTY=1
@PJL SET DUPLEX=OFF                      (or DUPLEX=ON plus BINDING=LONGEDGE|SHORTEDGE)
@PJL SET RESOLUTION=600
@PJL SET PAPERWIDTH=<image width in pixels>
@PJL SET PAPERLENGTH=<image height in pixels>
@PJL SET PAPER=A4
@PJL SET IMAGELEN=<n>                    repeated: n bytes of JBIG data follow
<n bytes>                                each chunk is at most 32768 bytes
@PJL SET PAGESTATUS=END
  -- end of pages --
@PJL EOJ
<ESC>%-12345X
```

## Page image

- 600 × 600 dpi, 1 bit per pixel, 1 = black.
- **The whole sheet**, not just the printable area. For A4 that is about 4958 × 7017
  pixels. The copier itself cannot print roughly the outer 1 to 4 mm.
- `PAPERWIDTH` and `PAPERLENGTH` are the image's width and height in pixels.
- **2-sided jobs:** the back of each sheet (pages 2, 4, ...) must be rotated 180 degrees,
  for both long-edge and short-edge binding.

## JBIG encoding

One JBIG1 (ITU-T T.82) bi-level image entity per page, split into `IMAGELEN` chunks. The
Windows driver's 20-byte header (BIH) is:

| Field | Value |
| --- | --- |
| DL, D | 0, 0 (one resolution layer) |
| P | 1 plane |
| XD, YD | width and height in pixels |
| L0 | YD (the whole page is one stripe) |
| MX, MY | 0, 0 (no adaptive template moves) |
| Order | 3 (ILEAVE, SMID) |
| Options | 0x48 (LRLTWO: two-line template; TPBON: typical prediction) |

With jbigkit this is `pbmtojbg -q -s <height> -m 0 -p 72 -o 3`, or in code:

```c
jbg_enc_init(&s, width, height, 1, planes, out, file);
jbg_enc_layers(&s, 0);
jbg_enc_options(&s, JBG_ILEAVE | JBG_SMID, JBG_LRLTWO | JBG_TPBON, height, 0, -1);
jbg_enc_out(&s);
```

## Values the Windows driver can send

| Key | Values |
| --- | --- |
| `PAPER` | `A3`, `A4`, `A5`, `A6`, `JISB4`, `JISB5`, `JISB6`, `LETTER`, `LEGAL`, `LEDGER`, `EXECUTIVE`, `INVOICE`, `FLS`, `COM10`, `DL`, `MLTC6`, `MLTM8K`, `MLTM16K`, `MLT114X224`, `CUSTOM` |
| `MEDIASOURCE` | `AUTO`, `TRAY1` to `TRAY4`, `MANUALFEED` |
| `MEDIATYPE` | `PLAIN`, `RECYCLE`, `ONESIDE`, `SPECIAL`, `TRANSPARENCY`, `CARDONE`, `CARDTWO`, `ENVELOPE`, plus `PLAINS`, `CARDONES`, `CARDTWOS`, `RECYCLES` |
| `ORIENTATION` | `PORTRAIT`, `LANDSCAPE` |
| `DUPLEX` / `BINDING` | `ON`, `OFF` / `LONGEDGE`, `SHORTEDGE` |
| Others seen | `COVERMEDIATYPE`, `COVERTRAY`, `COVER`, `BOOKLET`, `HOLDKEY`, `SECTION`, `SECTIONKEY`, `@PJL COPYEND` |

Only the values in the job structure above, the paper sizes in the PPD, `TRAY1`,
`MANUALFEED`, and both duplex bindings are used by this driver. Of those, Auto paper
source, A4, and both duplex modes have been tested on paper.
