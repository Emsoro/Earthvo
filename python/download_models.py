"""Download Earthvo TTS models from ModelScope (魔搭社区)."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

try:
    from modelscope import snapshot_download
except ImportError:
    print("Missing dependency: modelscope. Install with: pip install modelscope", file=sys.stderr)
    raise SystemExit(2)


ROOT = Path(__file__).resolve().parents[1]
MODELS_DIR = ROOT / "models"

KOKORO_VOICES = [
    "af_heart.bin",
    "af_bella.bin",
    "am_adam.bin",
    "bf_alice.bin",
    "bm_george.bin",
]

MODELS = [
    {
        "key": "moss_tts",
        "model_id": "openmoss/MOSS-TTS-Nano-100M-ONNX",
        "local_dir": MODELS_DIR / "moss" / "MOSS-TTS-Nano-100M-ONNX",
        "allow_patterns": [
            "*.onnx",
            "*.data",
            "*.model",
            "*.json",
            "README.md",
        ],
    },
    {
        "key": "moss_codec",
        "model_id": "openmoss/MOSS-Audio-Tokenizer-Nano-ONNX",
        "local_dir": MODELS_DIR / "moss" / "MOSS-Audio-Tokenizer-Nano-ONNX",
        "allow_patterns": [
            "*.onnx",
            "*.data",
            "*.json",
            "README.md",
        ],
    },
    {
        "key": "kokoro",
        "model_id": "onnx-community/Kokoro-82M-v1.0-ONNX",
        "local_dir": MODELS_DIR / "kokoro" / "Kokoro-82M-v1.0-ONNX",
        "allow_patterns": [
            "config.json",
            "configuration.json",
            "tokenizer.json",
            "tokenizer_config.json",
            "README.md",
            "onnx/model_quantized.onnx",
            *[f"voices/{voice}" for voice in KOKORO_VOICES],
        ],
    },
]


def human_size(num_bytes: int) -> str:
    size = float(num_bytes)
    for unit in ("B", "KB", "MB", "GB"):
        if size < 1024 or unit == "GB":
            return f"{size:.1f} {unit}" if unit != "B" else f"{int(size)} B"
        size /= 1024
    return f"{size:.1f} GB"


def check_local() -> None:
    print("Local model files:")
    for item in MODELS:
        local_dir: Path = item["local_dir"]
        if not local_dir.exists():
            print(f"  [{item['key']}] MISSING  {local_dir}")
            continue
        files = [p for p in local_dir.rglob("*") if p.is_file()]
        total = sum(p.stat().st_size for p in files)
        print(f"  [{item['key']}] {len(files)} files, {human_size(total)}  {local_dir}")
        for p in files:
            print(f"    {p.relative_to(local_dir)}  {human_size(p.stat().st_size)}")


def download(only: str | None) -> None:
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    selected = [m for m in MODELS if only is None or m["key"] == only]
    if not selected:
        print(f"Unknown --only value: {only}. Choose from: {', '.join(m['key'] for m in MODELS)}", file=sys.stderr)
        raise SystemExit(2)

    failures: list[str] = []
    for item in selected:
        local_dir: Path = item["local_dir"]
        local_dir.mkdir(parents=True, exist_ok=True)
        print(f"\n=== Downloading {item['key']} from ModelScope ===")
        print(f"model_id : {item['model_id']}")
        print(f"local_dir: {local_dir}")
        try:
            snapshot_download(
                item["model_id"],
                local_dir=str(local_dir),
                allow_patterns=item["allow_patterns"],
                revision="master",
            )
            print(f"=== Done: {item['key']} ===")
        except Exception as exc:  # noqa: BLE001 - report every model independently
            failures.append(f"{item['key']}: {exc}")
            print(f"=== FAILED: {item['key']}: {exc} ===", file=sys.stderr)

    check_local()
    if failures:
        print("\nFailures:", file=sys.stderr)
        for failure in failures:
            print(f"  - {failure}", file=sys.stderr)
        raise SystemExit(1)


def main() -> None:
    parser = argparse.ArgumentParser(description="Download Earthvo TTS models from ModelScope.")
    parser.add_argument("--only", choices=[m["key"] for m in MODELS], help="Download one model group only.")
    parser.add_argument("--check", action="store_true", help="Only print local model status.")
    args = parser.parse_args()

    if args.check:
        check_local()
    else:
        download(args.only)


if __name__ == "__main__":
    main()
