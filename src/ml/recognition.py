import os
os.environ["TF_CPP_MIN_LOG_LEVEL"] = "3"
os.environ["TF_ENABLE_ONEDNN_OPTS"] = "0"
import warnings
warnings.filterwarnings("ignore")

import sys
import numpy as np
import tensorflow as tf

model_path, image_path = sys.argv[1], sys.argv[2]

interpreter = tf.lite.Interpreter(model_path=model_path)
interpreter.allocate_tensors()
inp = interpreter.get_input_details()[0]
out = interpreter.get_output_details()[0]

# The app saves 784 raw brightness values: a 28 by 28 picture
pixels = np.fromfile(image_path, dtype=np.uint8).reshape(1, 28, 28, 1)
interpreter.set_tensor(inp["index"], pixels.astype(np.float32) / 255.0)
interpreter.invoke()

scores = interpreter.get_tensor(out["index"])[0]
best = int(np.argmax(scores))
import json
labels = json.load(open(os.path.join(os.path.dirname(__file__), "..", "..", "assets", "models", "labels.json"), encoding="utf-8"))
letter = labels[best]
print(letter, float(scores[best]))

