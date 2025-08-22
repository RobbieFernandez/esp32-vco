#!/bin/env python3 
import sys 
import pathlib
import typing
import math

# Size in bits of the lookup table's key value 
LUT_BITS = 16

WAVES_H_TEMPLATE="""
// DO NOT EDIT. This file was created by the generate_waves.py script

#ifndef WAVES_H 
#define WAVES_H

#include <stdint.h>

#define LUT_BITS {lut_bits}

extern const int16_t SINE_WAVE[{wave_size}];

#endif
"""

WAVES_C_TEMPLATE="""
// DO NOT EDIT. This file was created by the generate_waves.py script

#include "{base_filename}.h"

const int16_t SINE_WAVE[{wave_size}] = {wave_data};
"""


def generate_sine(length: int) -> typing.Iterable[float]:
    return (
        math.sin(((i+1) / length)  * 2 * math.pi)
        for i in range(length)
    )

def convert_sample(input: float, bits: int) -> int: 
    scaled = input / 2  # Convert from [-1, 1] to [-0.5, 0.5]
    return round(scaled * (math.pow(2, bits) - 1))

def main(filename: str):
    wave_size = 2 ** LUT_BITS
    wave_data = (convert_sample(s, 16) for s in generate_sine(wave_size))
    wave_data_str = "{{ {} }}".format(",".join(str(n) for n in wave_data))

    base_path = pathlib.PurePath(filename)

    template_data = {
        "lut_bits": LUT_BITS,
        "wave_size": wave_size,
        "base_filename": base_path.stem,
        "wave_data": wave_data_str 
    }

    header_filename = base_path.with_suffix(".h")
    with open(header_filename, "w") as f:
        f.write(WAVES_H_TEMPLATE.format(**template_data))


    source_filename = base_path.with_suffix(".c")
    with open(source_filename, "w") as f:
        f.write(WAVES_C_TEMPLATE.format(**template_data))

    
if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Missing required argument: filename", file=sys.stderr)
        sys.exit(1)
    
    main(sys.argv[1])