# Galaxy S24 Ultra: changing Wi-Fi beacon fields interrupt standby

On a locked, unplugged Galaxy S24 Ultra, changing the contents of one vendor-specific Wi-Fi beacon field reduced time in physical suspend from **86.0% to 13.8%**. Holding the field constant restored sleep on all three reversals. The phone stayed associated throughout each run.

The test uses a [Seeed XIAO ESP32-C5](SleepLab/SleepLab.ino) as a standalone WPA2 access point. No internet connection, enterprise network or phone app is required.

| Beacon field (EID 221) | Screen off, unplugged | Physical resumes | Resumes/min | Time suspended |
|---|---:|---:|---:|---:|
| Absent | 200.3 s | 24 | 7.2 | 82.3% |
| Fixed | 611.8 s | 52 | 5.1 | 86.0% |
| Changing | 341.2 s | 176 | 31.0 | 13.8% |

![Two runs showing sleep drop during each changing interval and recover in every subsequent fixed interval](data/timeline.png)

**Kernel evidence:** In the part of run 2 covered by the kernel log, **55/56** resumes during changes had a WLAN interrupt followed by Qualcomm `BEACON_RECV (26), vdev: 0 (STA) : (System Suspend)`. In the following fixed interval, **0/8** did. [Matched kernel events](data/wifi-kernel-exits.tsv)

**Tested device:** SM-S928U1 · Android 17 / One UI 9 · S928U1UES6EZK1 · WLAN driver `5.2.1.139P-260723A` · Qualcomm Kiwi firmware `2.0.0.3.1015.18`. These measurements describe suspend on one phone, not battery current or prevalence across models.

## Reproduce run 2 in about nine minutes

1. Attach the board's antenna. With Arduino-ESP32 4.0.0 installed, open [SleepLab.ino](SleepLab/SleepLab.ino) for XIAO ESP32-C5 with PSRAM enabled, or use Arduino CLI from this directory:

   ```sh
   board=esp32:esp32:XIAO_ESP32C5:PSRAM=enabled
   arduino-cli compile --fqbn "$board" SleepLab
   arduino-cli upload --fqbn "$board" -p /dev/ttyACM0 SleepLab
   ```

   Substitute the board's serial port. Open it at 115200 baud, DTR/RTS low, **LF only**. Send one command per line.

2. Send `p` immediately followed by a temporary 24-character ASCII password, without a space. Send `f` to install the fixed field. Connect the phone to **XiaoSleepLab** using that password and choose to stay connected without internet. The AP uses 5 GHz channel 40, 802.11ac, WPA2-PSK, 100 TU (102.4 ms), DTIM 1.
3. Start a Perfetto trace with the Linux ftrace event `power/suspend_resume` enabled. Unplug the phone, turn the screen off and leave it still. Keep the board on USB.
4. Start the timer with the field fixed. At each switch, send the command on the board's serial port without touching the phone.

   | Elapsed | 0:00 | 1:50 | 3:40 | 5:30 | 7:20 | 9:10 |
   |---|---|---|---|---|---|---|
   | Command | `f` | `v` | `f` | `v` | `f` | `?` |
   | Field | fixed | changing | fixed | changing | fixed | check status |

5. Confirm `clients=1 joins=1 leaves=0`. Collect a full phone bug report immediately for recent WLAN wake reasons. Look for repeated short sleeps ending in beacon wakes during both changing blocks and recovery in the fixed blocks. The kernel log can roll over before the trace ends.

Both modes reinstall the same 31-byte element (header `dd 1d 02 52 42 01`) roughly every 52 ms. Only the changing mode varies a counter and eight payload bytes. The sketch does not change the WMM settings. Send `n` to remove the element. The first run advertised 102 TU but its observed cadence was 100 TU; the included sketch matches run 2, which reproduced the effect with both at 100 TU.

## Verify the measurements

Run `python3 summarize.py` (standard library) to recompute both comparisons.

- [Phase boundaries](data/phases.tsv) and [suspend intervals](data/freezes.tsv) are in nanoseconds relative to each run's start. The graph shows the complete phases. The table excludes 20 seconds at **each** edge to allow for transitions. Every retained interval was screen-off and unplugged.
- Pair `timekeeping_freeze` start/end events in Perfetto's `suspend_resume` trace on the BOOTTIME clock. Sum the overlaps with each retained window for suspended time; count ends inside it for resumes. Pool by total exposure, not the mean of phase percentages.
- Kernel attribution uses separate windows in the retained log: 18:20:42–18:21:29.85 EST (changing) and 18:21:32–18:23:20 (fixed). The file includes transition events outside those windows. IRQ 364 was WLAN on this device. Blank values mean no match was established.

## Question for Samsung and Qualcomm WLAN engineering

Does the station beacon filter wake the host on unrelated vendor changes when tracking Wi-Fi Multimedia (WMM) updates?

- [Qualcomm CR 3703517](https://github.com/sonyxperiadev/vendor-qcom-opensource-wlan-qcacld-3.0/commit/a51e2a9f999964ea029245b511a1d50317f8d3df) enables `WOW_BEACON_EVENT` for station mode and replaces the temporary vendor-ID entry for BSS color with its assigned extension.
- [CR 3936867](https://github.com/sonyxperiadev/vendor-qcom-opensource-wlan-qcacld-3.0/commit/6638af29222c3f6aa29eb0450917e9be6d49d089) removes ERP from the same watch list to prevent frequent wakeups.
- [CR 3993105](https://github.com/sonyxperiadev/vendor-qcom-opensource-wlan-qcacld-3.0/commit/0145ae1bcd6f2dff8b7f36e1c59aa6dce4d5846f) restores `WLAN_ELEMID_VENDOR` to track WMM for certification case HE-5.87.1. The public [5.2.1.139P watch list](https://github.com/freak07/qca_cld/blob/fcbf915a39885e12e1175cfece6b0903553189d2/core/hdd/src/wlan_hdd_assoc.c#L179-L208) includes EID 221, and its [WMI request](https://github.com/freak07/qca_cld/blob/fcbf915a39885e12e1175cfece6b0903553189d2/core/wma/src/wma_features.c#L1055-L1134) carries element-ID bitmaps, not vendor IDs or types.

Those public sources suggest a mechanism. The effective filter and comparison logic in the tested firmware remain unconfirmed. A useful regression test would check that an unrelated vendor payload change leaves the host asleep while a genuine WMM update still takes effect.
