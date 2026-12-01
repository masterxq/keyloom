#!/bin/sh
# SPDX-FileCopyrightText: 2026 masterxq
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#
# Builds the data files of the keyboard, which are not part of the source tree:
#   <out>/prediction/<lang>.lm   word trigram model (tools/lm/build_lm.py) built from sentence collections
#   <out>/speech/<lang>/         speech recognition model (NeMo transducer, int8 ONNX export)
# for German (de) and English (en). Origin and license of each part are in prediction/SOURCES.<lang> and
# speech/<lang>/SOURCES.
#
# usage: build-data.sh <out> <download dir> [prediction-de] [speech-de] [prediction-en] [speech-en]   (default: all)
# Every download is pinned by its SHA-256; files already in the download directory are reused.

set -eu
[ $# -ge 2 ] || { echo "usage: $0 <out> <download dir> [prediction-de] [speech-de] [prediction-en] [speech-en]" >&2; exit 2; }
OUT=$1
DL=$2
shift 2
[ $# -gt 0 ] || set -- prediction-de speech-de prediction-en speech-en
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
CV=https://raw.githubusercontent.com/common-voice/common-voice/e983ce07e3f4a935b7958c77224c77b7bdc8079a/server/data
# Tatoeba sentences (CC-BY-2.0-FR) as released by OPUS
TATOEBA=https://object.pouta.csc.fi/OPUS-Tatoeba/v2026-07-08/mono
# NeMo stt_de_fastconformer_hybrid_large_pc (NVIDIA, CC-BY-4.0), transducer decoder, ONNX int8 export of sherpa-onnx
SPEECH_DE=https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-transducer-stt_de_fastconformer_hybrid_large_pc-int8.tar.bz2
# NeMo stt_en_fastconformer_hybrid_large_pc (NVIDIA, CC-BY-4.0), transducer decoder, ONNX int8 export of sherpa-onnx
SPEECH_EN=https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-nemo-fast-conformer-transducer-en-24500-int8.tar.bz2

prediction_de() {
	fetch $CV/de/wiki.de.txt 0a56f22ef1581449eedebe99c5f55137b339d8bb58d971709b028de3ceebef8c cv-wiki.de.txt
	fetch $CV/de/wiki.de.rerun-2022-01.txt 5357d22f0cc4d7222e81da87395f81dd4ded9affb7ef0736a922817e8bb61b8c cv-wiki.de.rerun-2022-01.txt
	fetch $CV/de/wiki.de.rerun-2022-08.txt 20fe674c2be4f7c4fa7fbee784bb74b7f7614902ba2258c8e253fb3ac41c9d55 cv-wiki.de.rerun-2022-08.txt
	fetch $CV/de/europarl-v7-de.txt 897693466d8b3a54573f2e7348ff632dc04d7e97a367294082d49734c7523107 cv-europarl-v7-de.txt
	fetch $CV/de/sentence-collector.txt de6bd33fc5742350690fa4be6197aafd9be2c6c9fe4b70b8c5c8670971acc117 cv-sentence-collector.txt
	fetch $CV/de/jf99.txt d92c56ae7f42931bb57a3ce35f7b201b831a3ea9129cb29eeb8d92a486de176b cv-jf99.txt
	fetch $TATOEBA/de.txt.gz e4fb0f128b93ae9f303e7701a1914bade25e921fa1cc3f978bcc19d91dd65a85 tatoeba-de.txt.gz
	gzip -dc "$DL/tatoeba-de.txt.gz" > "$DL/tatoeba-de.txt"
	mkdir -p "$OUT/prediction"
	python3 "$TOOLS/lm/build_lm.py" -o "$OUT/prediction/de.lm" --thin Tom,Maria,Mary,John \
		"$DL/tatoeba-de.txt:3" "$DL/cv-sentence-collector.txt:2" "$DL/cv-jf99.txt:2" \
		"$DL/cv-wiki.de.txt:1" "$DL/cv-wiki.de.rerun-2022-01.txt:1" "$DL/cv-wiki.de.rerun-2022-08.txt:1" \
		"$DL/cv-europarl-v7-de.txt:0.5"
	rm -f "$DL/tatoeba-de.txt"
	cat > "$OUT/prediction/SOURCES.de" <<-EOF
	de.lm: word trigram model built with tools/lm/build_lm.py from
	- Common Voice sentence collection, German (Mozilla, CC0-1.0):
	  $CV/de/{wiki.de,wiki.de.rerun-2022-01,wiki.de.rerun-2022-08,europarl-v7-de,sentence-collector,jf99}.txt
	- Tatoeba sentences, German (Tatoeba contributors, CC-BY-2.0-FR, https://tatoeba.org), release of OPUS:
	  $TATOEBA/de.txt.gz
	EOF
}

prediction_en() {
	fetch $CV/en/wiki.en.txt 438e55e8bc91dfa6cbe098a7233702c6b177c5ae07137a01d66b9c75c9789ae5 cv-wiki.en.txt
	fetch $CV/en/wiki.en.rerun-2021-11.txt 16647e64ba4124ccfeb7061e88ffb53261a16a15b7c4abcd2122b168b9f29639 cv-wiki.en.rerun-2021-11.txt
	fetch $CV/en/sentence-collector.txt 31ac8e200449ebd7aee4a8c6bd16d4dafd076cf11f7c3efe1035f0283712d136 cv-sentence-collector.en.txt
	fetch $CV/en/jf99.txt 0c2bcb8ad553d1f956b36a276a1f76749f4da808175fb375b8ce91af7e23933c cv-jf99.en.txt
	fetch $CV/en/harvsents.txt 6d11a74e46a93b9463c25843d5a1f33ffcdf299a721b35b01f32dd8dc3bea657 cv-harvsents.txt
	fetch $TATOEBA/en.txt.gz c346ffae6848cd92d3037c1437f1befba66882c3f38bc999b7fa502feea4df12 tatoeba-en.txt.gz
	gzip -dc "$DL/tatoeba-en.txt.gz" > "$DL/tatoeba-en.txt"
	mkdir -p "$OUT/prediction"
	python3 "$TOOLS/lm/build_lm.py" -o "$OUT/prediction/en.lm" --thin Tom,Mary,John,Maria \
		"$DL/tatoeba-en.txt:2" "$DL/cv-sentence-collector.en.txt:2" "$DL/cv-jf99.en.txt:2" "$DL/cv-harvsents.txt:2" \
		"$DL/cv-wiki.en.txt:1" "$DL/cv-wiki.en.rerun-2021-11.txt:1"
	rm -f "$DL/tatoeba-en.txt"
	cat > "$OUT/prediction/SOURCES.en" <<-EOF
	en.lm: word trigram model built with tools/lm/build_lm.py from
	- Common Voice sentence collection, English (Mozilla, CC0-1.0):
	  $CV/en/{wiki.en,wiki.en.rerun-2021-11,sentence-collector,jf99,harvsents}.txt
	- Tatoeba sentences, English (Tatoeba contributors, CC-BY-2.0-FR, https://tatoeba.org), release of OPUS:
	  $TATOEBA/en.txt.gz
	EOF
}

speech_de() {
	fetch $SPEECH_DE 73b3cce9f94a19fc04bc54b55abd576b622e3925a84ddd554a95e5984bc11677 speech-de.tar.bz2
	mkdir -p "$OUT/speech/de"
	for f in encoder.int8.onnx decoder.int8.onnx joiner.int8.onnx tokens.txt; do
		tar -xjf "$DL/speech-de.tar.bz2" -O --wildcards "*/$f" > "$OUT/speech/de/$f"
		[ -s "$OUT/speech/de/$f" ] || { echo "$f missing in the speech model archive" >&2; exit 1; }
	done
	cat > "$OUT/speech/de/SOURCES" <<-EOF
	Speech recognition model stt_de_fastconformer_hybrid_large_pc by NVIDIA, license CC-BY-4.0
	(https://catalog.ngc.nvidia.com/orgs/nvidia/teams/nemo/models/stt_de_fastconformer_hybrid_large_pc),
	transducer decoder exported to ONNX with int8 weights by the sherpa-onnx project:
	$SPEECH_DE
	EOF
}

speech_en() {
	fetch $SPEECH_EN 0a3323333a70360b6d85bc88b076ccaeeb31e90ce8cc1b72f322ba85d8d0632d speech-en.tar.bz2
	mkdir -p "$OUT/speech/en"
	for f in encoder.int8.onnx decoder.int8.onnx joiner.int8.onnx tokens.txt; do
		tar -xjf "$DL/speech-en.tar.bz2" -O --wildcards "*/$f" > "$OUT/speech/en/$f"
		[ -s "$OUT/speech/en/$f" ] || { echo "$f missing in the speech model archive" >&2; exit 1; }
	done
	cat > "$OUT/speech/en/SOURCES" <<-EOF
	Speech recognition model stt_en_fastconformer_hybrid_large_pc by NVIDIA, license CC-BY-4.0
	(https://huggingface.co/nvidia/stt_en_fastconformer_hybrid_large_pc),
	transducer decoder exported to ONNX with int8 weights by the sherpa-onnx project:
	$SPEECH_EN
	EOF
}

for part; do
	case $part in
	prediction-de | speech-de | prediction-en | speech-en) $(echo $part | tr - _) ;;
	*) echo "unknown part $part" >&2; exit 2 ;;
	esac
done
