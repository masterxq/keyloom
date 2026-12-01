#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 masterxq
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
"""
Builds the word trigram model of the keyboard (file format: src/prediction/ngrammodel.h).

Input: text files with one sentence per line, each with a weight (integer replication factor or a fraction
that keeps every n-th line). Steps: tokenisation into word forms (case kept), true-casing of the sentence-initial
word, vocabulary of the most frequent forms, interpolated modified Kneser-Ney estimates for orders 1..3, pruning
of rare bigrams and trigrams and conversion to backoff form.

usage: build_lm.py -o model.bin [--vocab N] [--min2 C] [--min3 C] [--thin WORD,...] [--thin-keep N] file[:weight] ...
  A weight of 3 counts every sentence three times, a weight of 0.5 keeps every second sentence.
  Lines of .tsv files are taken from the last column. --thin keeps only every N-th sentence (default 6) that
  contains one of the given words: example sentence collections overuse a few names.
"""

import argparse
import math
import re
import struct
import sys
from collections import Counter, defaultdict

WORD = re.compile(r"[^\W_]+(?:['\-][^\W_]+)*")
SENTENCE_END = re.compile(r"(?<=[.!?…])\s+(?=[^\W\d_])")
BITS = 18  # vocabulary ids below 2^18
UNK, BOS = 0, 1


def sentences(path, weight, thin=frozenset(), thin_keep=1):
    seen_thin = 0
    keep_every = 1
    repeat = 1
    if weight < 1:
        keep_every = round(1 / weight)
    else:
        repeat = int(weight)
    with open(path, encoding="utf-8", errors="replace") as f:
        for i, line in enumerate(f):
            if i % keep_every:
                continue
            line = line.rstrip("\n")
            if path.endswith(".tsv"):
                line = line.rsplit("\t", 1)[-1]
            line = line.replace("’", "'").replace("‘", "'")
            for s in SENTENCE_END.split(line):
                toks = WORD.findall(s)
                if thin and not thin.isdisjoint(toks):
                    seen_thin += 1
                    if seen_thin % thin_keep:
                        continue
                if toks:
                    yield toks, repeat


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", required=True)
    ap.add_argument("--vocab", type=int, default=200000)
    ap.add_argument("--min2", type=int, default=2, help="minimum count of a stored bigram")
    ap.add_argument("--min3", type=int, default=2, help="minimum count of a stored trigram")
    ap.add_argument("--thin", default="", help="comma separated words whose sentences are thinned out")
    ap.add_argument("--thin-keep", type=int, default=6, help="keep every n-th sentence with a --thin word")
    ap.add_argument("inputs", nargs="+")
    a = ap.parse_args()

    thin = frozenset(w for w in a.thin.split(",") if w)
    sources = []
    for spec in a.inputs:
        path, _, w = spec.partition(":")
        sources.append((path, float(w) if w else 1.0))

    # Pass 1: casing statistics outside the sentence-initial position, word counts
    print("pass 1: word forms", file=sys.stderr)
    inner = Counter()
    first = Counter()
    for path, w in sources:
        for toks, rep in sentences(path, w, thin, a.thin_keep):
            first[toks[0]] += rep
            for t in toks[1:]:
                inner[t] += rep

    def truecase(t):
        lo = t.lower()
        if lo != t and inner[lo] > inner[t]:
            return lo
        return t

    counts = Counter(inner)
    for t, c in first.items():
        counts[truecase(t)] += c
    del first

    words = [w for w, c in counts.most_common(a.vocab - 2) if c >= 2]
    vocab = ["<unk>", "<s>"] + words
    ids = {w: i for i, w in enumerate(vocab)}
    V = len(vocab)
    assert V < (1 << BITS)
    print(f"vocabulary {V}", file=sys.stderr)
    del counts

    # Pass 2: n-gram counts
    print("pass 2: n-grams", file=sys.stderr)
    tri = Counter()
    bi = Counter()
    uni = Counter()
    for path, w in sources:
        for toks, rep in sentences(path, w, thin, a.thin_keep):
            seq = [BOS] + [ids.get(truecase(toks[0]), UNK)] + [ids.get(t, UNK) for t in toks[1:]]
            for i in range(1, len(seq)):
                uni[seq[i]] += rep
                bi[(seq[i - 1] << BITS) | seq[i]] += rep
                if i >= 2:
                    tri[(((seq[i - 2] << BITS) | seq[i - 1]) << BITS) | seq[i]] += rep
    print(f"raw: {len(uni)} unigrams, {len(bi)} bigrams, {len(tri)} trigrams", file=sys.stderr)
    del inner

    mask = (1 << BITS) - 1

    def discounts(cnts, name):
        n = Counter()
        for c in cnts.values():
            if c <= 4:
                n[c] += 1
        y = n[1] / (n[1] + 2 * n[2])
        d = [0.0, 1 - 2 * y * n[2] / n[1], 2 - 3 * y * n[3] / n[2], 3 - 4 * y * n[4] / n[3]]
        # Replicated sources distort the counts of counts; fall back to one absolute discount then
        if not all(0 < d[i] < i for i in (1, 2, 3)):
            d = [0.0, y, y, y]
        print(f"discounts {name}: {d[1]:.3f} {d[2]:.3f} {d[3]:.3f}", file=sys.stderr)
        return d

    def disc(d, c):
        return d[min(c, 3)]

    # Adjusted counts: highest order raw, lower orders continuation counts
    # (n-grams that start with <s> keep their raw count, they have no left extension).
    print("adjusted counts", file=sys.stderr)
    bi_adj = Counter()
    for k in tri:
        bi_adj[k & ((1 << (2 * BITS)) - 1)] += 1
    for k, c in bi.items():
        if (k >> BITS) == BOS:
            bi_adj[k] = c
    uni_adj = Counter()
    for k in bi:
        uni_adj[k & mask] += 1

    d3 = discounts(tri, "3")
    d2 = discounts(bi_adj, "2")
    d1 = discounts(uni_adj, "1")

    # Unigram: interpolated with the uniform distribution
    tot1 = sum(uni_adj.values())
    gamma1_num = sum(disc(d1, c) for c in uni_adj.values())
    p1 = [0.0] * V
    for w in range(V):
        c = uni_adj.get(w, 0)
        p1[w] = (max(c - disc(d1, c), 0) + gamma1_num / V) / tot1 if w != BOS else 0.0
    p1[UNK] = max(p1[UNK], 1e-9)

    # Bigram: context sums over adjusted counts
    print("bigram estimates", file=sys.stderr)
    ctx2_sum = Counter()
    ctx2_gam = Counter()
    for k, c in bi_adj.items():
        h = k >> BITS
        ctx2_sum[h] += c
        ctx2_gam[h] += disc(d2, c)

    def p2_interp(h, w, c=None):
        s = ctx2_sum.get(h)
        if not s:
            return p1[w]
        if c is None:
            c = bi_adj.get((h << BITS) | w, 0)
        return (max(c - disc(d2, c), 0) + ctx2_gam[h] * p1[w]) / s

    # Trigram
    print("trigram estimates", file=sys.stderr)
    ctx3_sum = Counter()
    ctx3_gam = Counter()
    for k, c in tri.items():
        h = k >> BITS
        ctx3_sum[h] += c
        ctx3_gam[h] += disc(d3, c)

    # Pruning and conversion to backoff form
    print("pruning", file=sys.stderr)
    keep3 = {}
    for k, c in tri.items():
        if c >= a.min3 and (k & mask) != UNK:
            h = k >> BITS
            w = k & mask
            lower = p2_interp(h & mask, w)
            keep3[k] = (max(c - disc(d3, c), 0) + ctx3_gam[h] * lower) / ctx3_sum[h]
    del tri
    keep2 = {}
    for k, c in bi.items():
        h, w = k >> BITS, k & mask
        if w == UNK:
            continue
        if c >= a.min2:
            keep2[k] = p2_interp(h, w)
    # every bigram that is the context of a stored trigram must exist for the lookup
    for k in keep3:
        hk = k >> BITS
        if hk not in keep2:
            keep2[hk] = p2_interp(hk >> BITS, hk & mask)
    print(f"stored: {len(keep2)} bigrams, {len(keep3)} trigrams", file=sys.stderr)

    # Backoff weights: alpha(h) = (1 - sum_seen p(w|h)) / (1 - sum_seen p_lower(w|h'))
    print("backoff weights", file=sys.stderr)
    seen2 = defaultdict(lambda: [0.0, 0.0])
    for k, p in keep2.items():
        h, w = k >> BITS, k & mask
        e = seen2[h]
        e[0] += p
        e[1] += p1[w]
    bo1 = [0.0] * V
    for h, (sp, sl) in seen2.items():
        bo1[h] = math.log10(max(1e-9, 1 - sp) / max(1e-9, 1 - sl))

    def p2_backoff(h, w):
        p = keep2.get((h << BITS) | w)
        if p is not None:
            return p
        return 10 ** bo1[h] * p1[w]

    seen3 = defaultdict(lambda: [0.0, 0.0])
    for k, p in keep3.items():
        h, w = k >> BITS, k & mask
        e = seen3[h]
        e[0] += p
        e[1] += p2_backoff(h & mask, w)
    bo2 = {}
    for h, (sp, sl) in seen3.items():
        bo2[h] = math.log10(max(1e-9, 1 - sp) / max(1e-9, 1 - sl))

    # Write
    print("writing", file=sys.stderr)
    q = lambda x: max(-32767, min(0, int(round(x * 1000))))
    qb = lambda x: max(-32767, min(32767, int(round(x * 1000))))
    bigrams = sorted(keep2.items())
    trigrams = sorted(keep3.items())
    with open(a.o, "wb") as f:
        blob = bytearray()
        offs = []
        for wd in vocab:
            offs.append(len(blob))
            blob += wd.encode("utf-8")
        offs.append(len(blob))
        f.write(struct.pack("<4sIIIII", b"MXLM", 1, V, len(bigrams), len(trigrams), len(blob)))
        f.write(struct.pack(f"<{V + 1}I", *offs))
        f.write(blob)
        f.write(b"\0" * ((-len(blob)) % 4))
        f.write(struct.pack(f"<{V}f", *[math.log10(p) if p > 0 else -99.0 for p in p1]))
        f.write(struct.pack(f"<{V}h", *[qb(b) for b in bo1]))
        if V % 2:
            f.write(b"\0\0")
        # bigram index by first word
        start = [0] * (V + 1)
        for k, _ in bigrams:
            start[(k >> BITS) + 1] += 1
        for i in range(V):
            start[i + 1] += start[i]
        f.write(struct.pack(f"<{V + 1}I", *start))
        f.write(struct.pack(f"<{len(bigrams)}I", *[k & mask for k, _ in bigrams]))
        f.write(struct.pack(f"<{len(bigrams)}h", *[q(math.log10(p)) for _, p in bigrams]))
        f.write(struct.pack(f"<{len(bigrams)}h", *[qb(bo2.get(k, 0.0)) for k, _ in bigrams]))
        # trigram index by bigram position
        pos = {k: i for i, (k, _) in enumerate(bigrams)}
        tstart = [0] * (len(bigrams) + 1)
        for k, _ in trigrams:
            tstart[pos[k >> BITS] + 1] += 1
        for i in range(len(bigrams)):
            tstart[i + 1] += tstart[i]
        f.write(struct.pack(f"<{len(bigrams) + 1}I", *tstart))
        f.write(struct.pack(f"<{len(trigrams)}I", *[k & mask for k, _ in trigrams]))
        f.write(struct.pack(f"<{len(trigrams)}h", *[q(math.log10(p)) for _, p in trigrams]))
    print("done", file=sys.stderr)


if __name__ == "__main__":
    main()
