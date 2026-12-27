"""Converts Spotify's Basic Pitch to ncnn.

    npm pack @spotify/basic-pitch@1.0.1 && tar xf spotify-basic-pitch-1.0.1.tgz
    pip install numpy
    python convert_basic_pitch.py package/model ../models

The package has the network as a TensorFlow.js graph (Apache 2.0, Spotify). Its first half turns
sound into a picture of which pitches sound when, and is done by src/hum/Transcriber.cpp, which gets
the filters for it from here as named blobs. The six convolutions after that are one to one, with the
channels put first.
"""

import argparse
import json
import pathlib
import struct

import numpy as np

SAME = -233
RELU, SIGMOID = 1, 4


def read_weights(folder: pathlib.Path) -> dict:
    manifest = json.loads((folder / "model.json").read_text())["weightsManifest"]
    out = {}
    for group in manifest:
        data = b"".join((folder / path).read_bytes() for path in group["paths"])
        at = 0
        for w in group["weights"]:
            count = int(np.prod(w["shape"], dtype=int))
            dtype = np.dtype(w["dtype"])
            out[w["name"].split("model_1/")[-1]] = np.frombuffer(data, dtype, count, at).reshape(w["shape"])
            at += count * dtype.itemsize
    return out


class Writer:
    def __init__(self):
        self.layers = []
        self.bin = bytearray()

    def constant(self, name: str, a):
        """A blob that is there without any input: rows of numbers."""
        a = np.atleast_2d(a)
        size = f"0={a.shape[1]}" if len(a) == 1 else f"0={a.shape[1]} 1={a.shape[0]}"
        self.layers.append(f"MemoryData {name} 0 1 {name} {size}")
        self.bin += a.astype("<f4").tobytes()

    def layer(self, kind: str, ins: str, outs: str, args: str = ""):
        ins, outs = ins.split(), outs.split()
        self.layers.append(" ".join([kind, f"l{len(self.layers)}", str(len(ins)), str(len(outs)), *ins, *outs, args]).strip())

    def convolution(self, ins: str, outs: str, weights, bias, stride: int, activation: int):
        weights = weights.transpose(3, 2, 0, 1)
        count, _, height, width = weights.shape
        self.layer("Convolution", ins, outs, f"0={count} 1={width} 11={height} 3={stride} 13=1 4={SAME} 5=1 6={weights.size} 9={activation}")
        self.bin += struct.pack("<I", 0) + weights.astype("<f4").tobytes() + bias.astype("<f4").tobytes()

    def save(self, path: pathlib.Path):
        blobs = {blob for line in self.layers for blob in outputs_of(line)}
        text = "\n".join(["7767517", f"{len(self.layers)} {len(blobs)}", *self.layers]) + "\n"
        path.with_suffix(".param").write_text(text, newline="\n")
        path.with_suffix(".bin").write_bytes(self.bin)


def outputs_of(line: str) -> list:
    parts = line.split()
    ins, outs = int(parts[2]), int(parts[3])
    return parts[4 + ins : 4 + ins + outs]


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    args.add_argument("model", type=pathlib.Path)
    args.add_argument("folder", type=pathlib.Path)
    a = args.parse_args()
    w = read_weights(a.model)

    # Every octave is heard with the same filters, after halving the rate of the sound.
    filters = [w[f"cq_t2010v2_1/conv1d{'_%d' % n if n else ''}/ExpandDims_1"].reshape(256, -1) for n in range(26)]
    assert all(np.array_equal(f, filters[n % 3]) for n, f in enumerate(filters))
    out = Writer()
    out.constant("real", filters[0].T)
    out.constant("imaginary", filters[1].T)
    out.constant("lowpass", filters[2].T)
    out.constant("scales", w["cq_t2010v2_1/Sqrt"].reshape(-1))
    norm = [w[f"batch_normalization/FusedBatchNormV3/{n}"].reshape(-1)[0] for n in ("Scaled", "Offset")]
    out.constant("norm", np.array(norm))

    # In: 8 channels of 172 moments by 264 pitches, a third of a semitone apart.
    weights = lambda name: (w[f"{name}/Conv2D/ReadVariableOp"], w[f"{name}/BiasAdd/ReadVariableOp"])
    folded = lambda name: (w[f"{name}/Conv2D_weights"], w[f"{name}/Conv2D_bn_offset"])
    out.layer("Input", "", "in")
    out.layer("Split", "in", "in_0 in_1")
    out.convolution("in_0", "c0", *folded("conv2d_1"), 1, RELU)
    out.convolution("c0", "c1", *weights("contours-reduced"), 1, SIGMOID)
    out.layer("Split", "c1", "c2 contours")
    out.convolution("c2", "n0", *weights("conv2d_2"), 3, RELU)
    out.convolution("n0", "n1", *weights("conv2d_3"), 1, SIGMOID)
    out.layer("Split", "n1", "n2 notes")
    out.convolution("in_1", "o0", *folded("conv2d_4"), 3, RELU)
    out.layer("Concat", "n2 o0", "o1", "0=0")
    out.convolution("o1", "onsets", *weights("conv2d_5"), 1, SIGMOID)
    out.save(a.folder / "basic_pitch")


if __name__ == "__main__":
    main()
