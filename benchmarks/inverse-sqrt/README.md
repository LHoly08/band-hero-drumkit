# Inverse square root on the XIAO ESP32-C6 and ESP32-S3

This standalone ESP-IDF project runs from RAM. It does not need the BNO085 or the base peripherals. Loading it interrupts the current firmware until the board resets. Use the native USB Serial/JTAG connector and a data cable.

## Run on a board

From this directory with ESP-IDF activated, select the chip and its serial port. Use `esp32s3` for the S3. The default below is the stick board.

```bash
chip=esp32c6
port=/dev/ttyACM0
out="build-$chip"
idf.py -B "$out" -DIDF_TARGET="$chip" -DSDKCONFIG="$PWD/$out/sdkconfig" build &&
esptool --chip "$chip" -p "$port" --no-stub load-ram "$out/inverse_sqrt.bin" &&
idf.py -B "$out" -p "$port" monitor --no-reset
```

Exit the monitor with Ctrl+] and reset the board to resume its installed firmware. Use [ESP-IDF RAM loading](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c6/api-reference/kconfig-reference.html#config-app-build-type) as shown above. No flash write is needed.

## Read the results

Every two seconds the benchmark prints two groups of results for the standard reciprocal square root and the two- and three-iteration approximations. The synthetic squared norms cover near-unit quaternions and the accepted horizontal calibration range. The fixed tip axis is evaluated at compile time in the stick firmware.

Each row reports median and minimum CPU cycles per input over 31 batches of 128 values, including loop and buffer access costs. Interrupts remain enabled. The maximum relative error uses a double-precision reference outside the timed interval. Compare rows within the same chip and input group. The median is a typical batch result and the minimum helps identify interrupt noise.

These are isolated RAM timings. They exclude flash cache effects, the rest of the orientation update, sensor I/O and radio traffic. Test the chosen version in the full firmware before drawing conclusions about hit latency.
