#!/usr/bin/env python
"""Batch driver for testing failure_capture with batch interfaces.

Usage: dakota_batch_failure.py {text|json} {always|once} params_file results_file

Each evaluation is computed with text_book (as in dakota_batch.py), but
evaluations whose eval id is divisible by 3 report failure:
  always -- they always fail (for recover / abort tests)
  once   -- they fail only when the batch also contains an id NOT divisible
            by 3. Original batches of consecutive ids always do; a retry
            batch made up solely of the previously failed evaluations does
            not, so the retry succeeds. This keeps the driver stateless.
"""
import json
import os
import sys

fmt, mode, params_file, results_file = sys.argv[1:5]
params_tmp_file = params_file + ".tmp"
results_tmp_file = results_file + ".tmp"

# Split the batch parameters file into per-evaluation blocks. Each block
# ends with its "metadata" line; the "eval_id" line precedes it and has the
# form "<batch_id>:<eval_id> eval_id" (possibly with more ':'-separated tags).
blocks = []
current = []
with open(params_file) as pif:
    for line in pif:
        current.append(line)
        if " metadata" in line:
            blocks.append(current)
            current = []

def eval_id_of(block):
    for line in block:
        fields = line.split()
        if len(fields) == 2 and fields[1] == "eval_id":
            return int(fields[0].split(":")[-1])
    raise RuntimeError("no eval_id line found in parameters block")

ids = [eval_id_of(b) for b in blocks]
mixed_batch = any(i % 3 != 0 for i in ids)

def fails(eval_id):
    if eval_id % 3 != 0:
        return False
    return mode == "always" or mixed_batch

def text_book(block):
    with open(params_tmp_file, "w") as pof:
        pof.writelines(block)
    os.system("text_book %s %s" % (params_tmp_file, results_tmp_file))
    with open(results_tmp_file) as tr:
        return tr.read()

if fmt == "text":
    with open(results_file, "w") as dr:
        for block, eval_id in zip(blocks, ids):
            dr.write("#\n")
            dr.write("FAIL\n" if fails(eval_id) else text_book(block))
else:
    results = []
    for block, eval_id in zip(blocks, ids):
        if fails(eval_id):
            results.append({"fail": True})
            continue
        # text_book writes "<value> <label>" lines for function values
        functions = {}
        for line in text_book(block).splitlines():
            fields = line.split()
            if len(fields) == 2:
                functions[fields[1]] = float(fields[0])
        results.append({"functions": functions})
    with open(results_file, "w") as dr:
        json.dump(results, dr)
