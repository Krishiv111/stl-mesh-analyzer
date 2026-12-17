"""Train the part classifier and export it to ONNX.

    ./build/stldataset ml/data/train.csv --per-class 600 --seed 1
    ./build/stldataset ml/data/test.csv  --per-class 150 --seed 999
    python ml/train.py

Features are computed in C++ (stl::shapeFeatures), so training and inference
can't drift apart. The model is StandardScaler + a small MLP, exported with
the class names and feature version stored in the ONNX metadata.
"""
import argparse
import csv
import sys
from pathlib import Path

import numpy as np
import onnx
import onnxruntime as ort
from skl2onnx import to_onnx
from sklearn.metrics import accuracy_score, classification_report, confusion_matrix
from sklearn.neural_network import MLPClassifier
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler

ROOT = Path(__file__).resolve().parent


def load(path):
    with open(path) as f:
        version = int(f.readline().strip().split("=")[1])
        rows = list(csv.reader(f))
    header, rows = rows[0], rows[1:]
    y = np.array([int(r[0]) for r in rows])
    names = {int(r[0]): r[1] for r in rows}
    X = np.array([[float(v) for v in r[2:]] for r in rows], dtype=np.float32)
    return X, y, [names[i] for i in range(len(names))], header[2:], version


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--train", default=ROOT / "data/train.csv")
    ap.add_argument("--test", default=ROOT / "data/test.csv")
    ap.add_argument("--out", default=ROOT.parent / "models/part_classifier.onnx")
    args = ap.parse_args()

    X, y, classes, features, version = load(args.train)
    Xt, yt, classes_t, _, version_t = load(args.test)
    assert classes == classes_t and version == version_t, "train/test sets don't match"
    print(f"train {X.shape}, test {Xt.shape}, {len(classes)} classes, feature version {version}")

    model = make_pipeline(
        StandardScaler(),
        MLPClassifier(hidden_layer_sizes=(64, 32), alpha=1e-3, max_iter=3000, random_state=0),
    )
    model.fit(X, y)
    pred = model.predict(Xt)
    acc = accuracy_score(yt, pred)

    report = [f"held-out accuracy: {acc:.4f}  ({len(yt)} parts, unseen random seed)", ""]
    report.append(classification_report(yt, pred, target_names=classes, digits=3))
    cm = confusion_matrix(yt, pred)
    report.append("confusion matrix (rows = true, cols = predicted)")
    report.append(" " * 9 + " ".join(f"{c[:7]:>7}" for c in classes))
    for name, row in zip(classes, cm):
        report.append(f"{name:>8} " + " ".join(f"{v:7d}" for v in row))
    text = "\n".join(report)
    print(text)
    (ROOT / "metrics.txt").write_text(text + "\n")

    onx = to_onnx(model, X[:1], options={id(model.steps[-1][1]): {"zipmap": False}},
                  target_opset={"": 17, "ai.onnx.ml": 3})
    for key, value in [("labels", ",".join(classes)), ("feature_version", str(version)),
                       ("feature_count", str(X.shape[1])), ("features", ",".join(features))]:
        entry = onnx.StringStringEntryProto(key=key, value=value)
        onx.metadata_props.append(entry)
    onx.doc_string = "STL part-family classifier (stl-mesh-analyzer)"
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    onnx.save(onx, args.out)

    # The exported model must agree with scikit-learn.
    sess = ort.InferenceSession(str(args.out), providers=["CPUExecutionProvider"])
    labels, probs = sess.run(None, {sess.get_inputs()[0].name: Xt})
    agree = np.mean(labels == pred)
    max_diff = np.abs(probs - model.predict_proba(Xt)).max()
    print(f"\nONNX vs sklearn: labels agree {agree:.4f}, max prob diff {max_diff:.2e}")
    print(f"inputs {[i.name for i in sess.get_inputs()]}, outputs {[o.name for o in sess.get_outputs()]}")
    print(f"saved {args.out} ({Path(args.out).stat().st_size / 1024:.1f} KiB)")
    if agree < 1.0:
        sys.exit("exported model disagrees with scikit-learn")


if __name__ == "__main__":
    main()
