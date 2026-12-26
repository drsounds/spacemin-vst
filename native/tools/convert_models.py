"""Converts MediaPipe's hand models to ncnn.

    pip install numpy tflite            # and, for --check: ncnn ai-edge-litert
    python convert_models.py hand_landmarker.task ../models --check

hand_landmarker.task is a zip with two TensorFlow Lite models (Apache 2.0, Google). They only use a
handful of operators, so each is written out one to one. TensorFlow keeps channels last and ncnn
first, so the weights are turned around; the detector's outputs are left as pictures (channels
first), and HandTracker.cpp reads them in the order TensorFlow would have flattened them.
"""

import argparse
import pathlib
import struct
import zipfile

import numpy as np
import tflite

MODELS = {
    "hand_detector.tflite": "hand_detector",
    "hand_landmarks_detector.tflite": "hand_landmarks",
}
OPS = {v: k for k, v in vars(tflite.BuiltinOperator).items() if isinstance(v, int)}
FP16_TAG = 0x01306B47
SAME = -233


class Converter:
    def __init__(self, data: bytes):
        self.model = tflite.Model.GetRootAsModel(data, 0)
        self.graph = self.model.Subgraphs(0)
        self.layers = []  # [type, inputs, outputs, params]
        self.bin = bytearray()
        self.constants = {}
        self.outputs = []

    def shape(self, t):
        return [int(x) for x in self.graph.Tensors(t).ShapeAsNumpy()]

    def constant(self, t):
        """The value of a weight, looking through the float16 -> float32 step."""
        t = self.constants.get(t, t)
        tensor = self.graph.Tensors(t)
        dtype = {0: np.float32, 1: np.float16, 2: np.int32}[tensor.Type()]
        raw = self.model.Buffers(tensor.Buffer()).DataAsNumpy()
        return np.frombuffer(raw.tobytes(), dtype).reshape(self.shape(t))

    def write_fp16(self, a):
        raw = a.astype("<f2").tobytes()
        self.bin += struct.pack("<I", FP16_TAG) + raw + b"\0" * (-len(raw) % 4)

    def write_fp32(self, a):
        self.bin += a.astype("<f4").tobytes()

    def add(self, kind, inputs, outputs, **params):
        self.layers.append([kind, [f"t{i}" for i in inputs], [f"t{o}" for o in outputs], params])

    @staticmethod
    def options(op, kind):
        table = op.BuiltinOptions()
        options = kind()
        options.Init(table.Bytes, table.Pos)
        return options

    @staticmethod
    def activation(code):
        if code == tflite.ActivationFunctionType.NONE:
            return {}
        assert code == tflite.ActivationFunctionType.RELU6
        return {"9": 3, "-23310": "2,0.0,6.0"}

    def convolution(self, op, i, o, depthwise):
        c = self.options(op, tflite.DepthwiseConv2DOptions if depthwise else tflite.Conv2DOptions)
        assert c.DilationHFactor() == 1 and c.StrideH() == c.StrideW()
        weights = self.constant(i[1])
        if depthwise:
            assert c.DepthMultiplier() == 1
            weights = weights.transpose(3, 0, 1, 2)
        else:
            weights = weights.transpose(0, 3, 1, 2)
        assert weights.shape[2] == weights.shape[3]
        pad = SAME if c.Padding() == tflite.Padding.SAME else 0
        params = {"0": weights.shape[0], "1": weights.shape[2], "3": c.StrideH(), "4": pad}
        params |= {"5": 1, "6": weights.size}
        if depthwise:
            params["7"] = weights.shape[0]
        params |= self.activation(c.FusedActivationFunction())
        self.add("ConvolutionDepthWise" if depthwise else "Convolution", i[:1], o, **params)
        self.write_fp16(weights)
        self.write_fp32(self.constant(i[2]))

    def convert(self):
        g = self.graph
        self.layers.append(["Input", [], [f"t{g.Inputs(0)}"], {}])
        for n in range(g.OperatorsLength()):
            op = g.Operators(n)
            code = self.model.OperatorCodes(op.OpcodeIndex())
            kind = OPS[max(code.BuiltinCode(), code.DeprecatedBuiltinCode())]
            i = [int(x) for x in op.InputsAsNumpy()]
            o = [int(x) for x in op.OutputsAsNumpy()]
            if kind == "DEQUANTIZE":
                self.constants[o[0]] = i[0]
            elif kind in ("CONV_2D", "DEPTHWISE_CONV_2D"):
                self.convolution(op, i, o, kind != "CONV_2D")
            elif kind == "PRELU":
                slope = self.constant(i[1]).reshape(-1)
                self.add("PReLU", i[:1], o, **{"0": slope.size})
                self.write_fp32(slope)
            elif kind == "ADD":
                self.add("BinaryOp", i, o, **{"0": 0})
            elif kind == "MAX_POOL_2D":
                c = self.options(op, tflite.Pool2DOptions)
                assert c.FilterHeight() == c.FilterWidth() == c.StrideH() == 2
                self.add("Pooling", i, o, **{"0": 0, "1": 2, "2": 2, "5": 1})
            elif kind == "PAD":
                pads = self.constant(i[1])
                assert not pads[:3].any() and pads[3][0] == 0
                self.add("Padding", i[:1], o, **{"8": int(pads[3][1])})
            elif kind == "RESIZE_BILINEAR":
                c = self.options(op, tflite.ResizeBilinearOptions)
                assert c.HalfPixelCenters() and not c.AlignCorners()
                self.add("Interp", i[:1], o, **{"0": 2, "3": self.shape(o[0])[1], "4": self.shape(o[0])[2]})
            elif kind == "MEAN":
                self.add("Pooling", i[:1], o, **{"0": 1, "4": 1})
            elif kind == "FULLY_CONNECTED":
                weights = self.constant(i[1])
                self.add("InnerProduct", i[:1], o, **{"0": weights.shape[0], "1": 1, "2": weights.size})
                self.write_fp16(weights)
                self.write_fp32(self.constant(i[2]))
            elif kind == "LOGISTIC":
                self.add("Sigmoid", i, o)
            elif kind in ("RESHAPE", "CONCATENATION"):
                # Only at the detector's end: its outputs are taken before these.
                self.outputs += [t for t in i if kind == "RESHAPE" and len(self.shape(t)) == 4]
            else:
                raise NotImplementedError(kind)
        self.outputs = self.outputs or [int(t) for t in g.OutputsAsNumpy()]

    def param(self) -> str:
        self.split_shared()
        names = {f"t{self.graph.Inputs(0)}": "in"}
        names |= {f"t{t}": f"out{n}" for n, t in enumerate(self.outputs)}
        blobs = {b for _, _, outs, _ in self.layers for b in outs}
        lines = ["7767517", f"{len(self.layers)} {len(blobs)}"]
        for n, (kind, ins, outs, params) in enumerate(self.layers):
            args = [f"{k}={v}" for k, v in params.items()]
            blobs_of = [names.get(b, b) for b in ins + outs]
            lines.append(" ".join([kind, f"l{n}", str(len(ins)), str(len(outs)), *blobs_of, *args]))
        return "\n".join(lines) + "\n"

    def split_shared(self):
        """In ncnn a result can be used once; more users need a Split."""
        users = {}
        for layer in self.layers:
            for slot, blob in enumerate(layer[1]):
                users.setdefault(blob, []).append((layer, slot))
        out = []
        for layer in self.layers:
            out.append(layer)
            for blob in layer[2]:
                if len(users.get(blob, [])) > 1:
                    copies = [f"{blob}_{k}" for k in range(len(users[blob]))]
                    out.append(["Split", [blob], copies, {}])
                    for copy, (user, slot) in zip(copies, users[blob]):
                        user[1][slot] = copy
        self.layers = out


def check(name: str, tfl: bytes, folder: pathlib.Path, outputs):
    import ncnn
    from ai_edge_litert.interpreter import Interpreter

    reference = Interpreter(model_content=tfl)
    reference.allocate_tensors()
    size = reference.get_input_details()[0]["shape"][1]
    picture = np.random.default_rng(1).random((1, size, size, 3), np.float32)
    reference.set_tensor(reference.get_input_details()[0]["index"], picture)
    reference.invoke()

    net = ncnn.Net()
    net.load_param(str(folder / f"{name}.param"))
    net.load_model(str(folder / f"{name}.bin"))
    run = net.create_extractor()
    # The Mat only points at the array, so the array has to stay.
    planes = np.ascontiguousarray(picture[0].transpose(2, 0, 1))
    run.input("in", ncnn.Mat(planes))
    got = [np.array(run.extract(f"out{n}")[1]) for n in range(len(outputs))]
    if name == "hand_detector":
        flat = lambda a, width: a.transpose(1, 2, 0).reshape(-1, width)
        # Outputs come in pairs, scores then boxes; the finer grid goes first.
        parts = sorted((flat(a, 18 if a.shape[0] % 18 == 0 else 1) for a in got), key=lambda a: -len(a))
        got = [np.concatenate([p for p in parts if p.shape[1] == width]) for width in (18, 1)]
    for want, have in zip(reference.get_output_details(), got):
        expected = reference.get_tensor(want["index"]).reshape(-1)
        off = np.abs(expected - have.reshape(-1)).max()
        print(f"{name} {want['name']}: largest difference {off:.5f} (values up to {np.abs(expected).max():.2f})")
        assert off < 0.02 * max(1.0, np.abs(expected).max())


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    args.add_argument("task", type=pathlib.Path)
    args.add_argument("folder", type=pathlib.Path)
    args.add_argument("--check", action="store_true", help="compare with TensorFlow Lite")
    a = args.parse_args()
    with zipfile.ZipFile(a.task) as task:
        for file, name in MODELS.items():
            data = task.read(file)
            converter = Converter(data)
            converter.convert()
            (a.folder / f"{name}.param").write_text(converter.param(), newline="\n")
            (a.folder / f"{name}.bin").write_bytes(converter.bin)
            if a.check:
                check(name, data, a.folder, converter.outputs)


if __name__ == "__main__":
    main()
