#!/bin/sh
# SPDX-FileCopyrightText: 2026 masterxq
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#
# Builds the data files of the keyboard, which are not part of the source tree:
#   <out>/prediction/de.lm   German word trigram model (tools/lm/build_lm.py) built from sentence collections
#   <out>/speech/de/         German speech recognition model (NeMo transducer, int8 ONNX export)
# Each part has a SOURCES file with origin and license next to it.
#
# usage: build-data.sh <out> <download dir> [prediction] [speech]   (default: both)
# Every download is pinned by its SHA-256; files already in the download directory are reused.

set -eu
[ $# -ge 2 ] || { echo "usage: $0 <out> <download dir> [prediction] [speech]" >&2; exit 2; }
OUT=$1
DL=$2
shift 2
[ $# -gt 0 ] || set -- prediction speech
TOOLS=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$OUT" "$DL"

fetch() { # fetch <url> <sha256> <file>
	if ! echo "$2  $DL/$3" | sha256sum -c --status 2>/dev/null; then
		rm -f "$DL/$3"
		curl -fsSL --retry 3 -o "$DL/$3.part" "$1"
		mv "$DL/$3.part" "$DL/$3"
		echo "$2  $DL/$3" | sha256sum -c --status || { echo "checksum mismatch: $1" >&2; exit 1; }
	fi
}

# Common Voice sentence collection (CC0-1.0), fixed commit
CV=https://raw.githubusercontent.com/common-voice/common-voice/e983ce07e3f4a935b7958c77224c77b7bdc8079a/server/data/de
# Tatoeba sentences (CC-BY-2.0-FR) as released by OPUS
TATOEBA=https://object.pouta.csc.fi/OPUS-Tatoeba/v2026-07-08/mono/de.txt.gz
# NeMo stt_de_fastconformer_hybrid_large_pc (NVIDIA, CC-BY-4.0), transducer decoder, ONNX int8 export of sherpa-onnx
SPEECH=https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-transducer-stt_de_fastconformer_hybrid_large_pc-int8.tar.bz2

prediction() {
	fetch $CV/wiki.de.txt 0a56f22ef1581449eedebe99c5f55137b339d8bb58d971709b028de3ceebef8c cv-wiki.de.txt
	fetch $CV/wiki.de.rerun-2022-01.txt 5357d22f0cc4d7222e81da87395f81dd4ded9affb7ef0736a922817e8bb61b8c cv-wiki.de.rerun-2022-01.txt
	fetch $CV/wiki.de.rerun-2022-08.txt 20fe674c2be4f7c4fa7fbee784bb74b7f7614902ba2258c8e253fb3ac41c9d55 cv-wiki.de.rerun-2022-08.txt
	fetch $CV/europarl-v7-de.txt 897693466d8b3a54573f2e7348ff632dc04d7e97a367294082d49734c7523107 cv-europarl-v7-de.txt
	fetch $CV/sentence-collector.txt de6bd33fc5742350690fa4be6197aafd9be2c6c9fe4b70b8c5c8670971acc117 cv-sentence-collector.txt
	fetch $CV/jf99.txt d92c56ae7f42931bb57a3ce35f7b201b831a3ea9129cb29eeb8d92a486de176b cv-jf99.txt
	fetch $TATOEBA e4fb0f128b93ae9f303e7701a1914bade25e921fa1cc3f978bcc19d91dd65a85 tatoeba-de.txt.gz
	gzip -dc "$DL/tatoeba-de.txt.gz" > "$DL/tatoeba-de.txt"
	mkdir -p "$OUT/prediction"
	python3 "$TOOLS/lm/build_lm.py" -o "$OUT/prediction/de.lm" --thin Tom,Maria,Mary,John \
		"$DL/tatoeba-de.txt:3" "$DL/cv-sentence-collector.txt:2" "$DL/cv-jf99.txt:2" \
		"$DL/cv-wiki.de.txt:1" "$DL/cv-wiki.de.rerun-2022-01.txt:1" "$DL/cv-wiki.de.rerun-2022-08.txt:1" \
		"$DL/cv-europarl-v7-de.txt:0.5"
	rm -f "$DL/tatoeba-de.txt"
	cat > "$OUT/prediction/SOURCES" <<-EOF
	de.lm: word trigram model built with tools/lm/build_lm.py from
	- Common Voice sentence collection, German (Mozilla, CC0-1.0):
	  $CV/{wiki.de,wiki.de.rerun-2022-01,wiki.de.rerun-2022-08,europarl-v7-de,sentence-collector,jf99}.txt
	- Tatoeba sentences, German (Tatoeba contributors, CC-BY-2.0-FR, https://tatoeba.org), release of OPUS:
	  $TATOEBA
	EOF
}

speech() {
	fetch $SPEECH 73b3cce9f94a19fc04bc54b55abd576b622e3925a84ddd554a95e5984bc11677 speech-de.tar.bz2
	mkdir -p "$OUT/speech/de"
	for f in encoder.int8.onnx decoder.int8.onnx joiner.int8.onnx tokens.txt; do
		tar -xjf "$DL/speech-de.tar.bz2" -O --wildcards "*/$f" > "$OUT/speech/de/$f"
		[ -s "$OUT/speech/de/$f" ] || { echo "$f missing in the speech model archive" >&2; exit 1; }
	done
	cat > "$OUT/speech/de/SOURCES" <<-EOF
	Speech recognition model stt_de_fastconformer_hybrid_large_pc by NVIDIA, license CC-BY-4.0
	(https://catalog.ngc.nvidia.com/orgs/nvidia/teams/nemo/models/stt_de_fastconformer_hybrid_large_pc),
	transducer decoder exported to ONNX with int8 weights by the sherpa-onnx project:
	$SPEECH
	EOF
}

for part; do
	case $part in
	prediction | speech) $part ;;
	*) echo "unknown part $part" >&2; exit 2 ;;
	esac
done
