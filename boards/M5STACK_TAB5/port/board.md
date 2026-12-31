# ESP-VISION M5Stack Tab5

The firmware targets the M5Stack Tab5 with an ESP32-P4 v1.x chip, 16 MiB Flash and 32 MiB PSRAM. It provides the USB REPL and EV-MUX, SC2356 CSI capture through the SC202CS-compatible driver, ST7121/ST7123 LCD initialization, and a default 1280x720 RGB565 camera-to-LCD preview. Touch, microSD and the ESP32-C6 wireless coprocessor remain outside the current scope.

## Default preview (`main.py`)

The default script previews the camera on the LCD at native 1280x720, mirrored left-right. After the auto exposure settles it detaches the IPA controller and locks the image manually:

| Step | Setting | Why |
|------|---------|-----|
| Detach IPA | `sensor.set_ipa(False)` | The stock `ian` white-balance model is calibrated for SC202CS. On the SC2356 it settles about 18% high on red and 32% high on blue, which leaves a magenta cast, and it rewrites manual ISP writes on every statistics tick. |
| Colour matrix | `CCM_STRENGTH` (0.5) blend of the stock matrix and identity | An identity matrix leaves the raw sensor colours washed out. The stock matrix is calibrated for SC202CS, so full strength risks a cast on this sensor. Its rows sum to 1, so neutral colours stay neutral. |
| White balance | `rg=1.49`, `bg=1.52` | Measured on device on a neutral target; whole-frame R/G and B/G are within a few percent of 1. |
| Lens shading | Stock green table copied to all four planes | The stock red table lifts the red plane to 3.10x at the frame edges but green only to 2.24x, which tints the borders pink. With shading correction off, the SC2356 red/green ratio is flat across the frame, so it needs brightness correction only. |
| Denoise | Off | The denoiser keeps its low-light strength after the IPA controller is detached and softens the whole picture. |
| Mirror | `sensor.set_hmirror(True)` | Makes the on-screen preview read naturally. |

Known limits:

- The white balance is a fixed setting for indoor lighting. Retune it under a different illuminant; `m5stack-tab5/tests/wb_sweep.py` in the workspace tries several gain pairs and prints the channel means.
- Automatic exposure, gamma and colour adaptation stop with the IPA controller.
- On ESP32-P4 v1.x the ISP has no white-balance gain block, so `esp_video` folds the white-balance gains into the colour-matrix columns. The matrix is therefore applied together with the gains, not separately.

## Other Tab5 details

- The Tab5 ISP path keeps the official SC202CS IPA calibration file (`sc202cs_tab5.json`) unchanged. Rescaling its white-balance locus without the rest of the `ian` model made colours worse, so the file is not tuned for the SC2356.
- ESP32-P4 v1.x limits ISP colour-matrix coefficients to +/-4. The calibrated tables exceed that range, so the build scales each matrix uniformly to fit, which keeps the colour ratios.
- Sub-HD captures replicate the last PPA-written row over the tail left by the engine's 1/16 fixed-point scale quantization, so snapshots have no black bottom bar.
- Runtime IPA/ISP control is enabled for validation.
