#!/usr/bin/env python3
"""Extrai o sysroot/toolchain QNX de uma imagem OCI/Docker sem precisar do daemon Docker.

Projetado para ambientes sem Docker (como Google Colab). Consulta a Docker Registry v2 API
via HTTPS, renova o token bearer a cada camada e extrai apenas os prefixos relevantes
(ex.: root/bbndk, root/qnx, opt/, usr/local/) aplicando whiteouts OCI (.wh.*).
"""

import argparse
import json
import os
import posixpath
import shutil
import sys
import tarfile
import urllib.request

DEFAULT_PREFIXES = (
    "root/bbndk",
    "root/qnx800",
    "root/qnx",
    "root/toolchain-gcc9-archive",
    "qnx800",
    "opt/",
    "usr/local/",
)

EXCLUDE_PREFIXES = (
    "root/bbndk/ide/",
    "root/bbndk/qnx6/host/linux/x86/usr/qde/",
    "usr/share/doc/",
    "usr/share/man/",
    "var/cache/",
    "var/lib/apt/",
)


def parse_image(image_ref):
    if ":" in image_ref:
        repo, tag = image_ref.rsplit(":", 1)
    else:
        repo, tag = image_ref, "latest"
    if "/" not in repo:
        repo = "library/" + repo
    return repo, tag


def get_token(repo):
    url = (
        "https://auth.docker.io/token"
        f"?service=registry.docker.io&scope=repository:{repo}:pull"
    )
    with urllib.request.urlopen(url, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))["token"]


def fetch_manifest(repo, tag, token):
    url = f"https://registry-1.docker.io/v2/{repo}/manifests/{tag}"
    accept = ", ".join([
        "application/vnd.oci.image.manifest.v1+json",
        "application/vnd.docker.distribution.manifest.v2+json",
        "application/vnd.oci.image.index.v1+json",
        "application/vnd.docker.distribution.manifest.list.v2+json",
    ])
    req = urllib.request.Request(
        url,
        headers={"Authorization": f"Bearer {token}", "Accept": accept},
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        data = json.loads(resp.read().decode("utf-8"))

    # Se for multi-arch index, seleciona linux/amd64
    if "manifests" in data and "layers" not in data:
        chosen = None
        for m in data["manifests"]:
            plat = m.get("platform", {})
            if plat.get("os") == "linux" and plat.get("architecture") == "amd64":
                chosen = m["digest"]
                break
        if not chosen:
            chosen = data["manifests"][0]["digest"]
        return fetch_manifest(repo, chosen, token)

    return data


def normalize_member(name):
    norm = posixpath.normpath(name.lstrip("./"))
    if norm in ("", "."):
        return ""
    if norm.startswith("..") or "/../" in norm:
        return ""
    return norm


def matches_filters(rel_path, include_prefixes, exclude_prefixes):
    if not rel_path:
        return False
    if include_prefixes:
        if not any(
            rel_path == p.rstrip("/") or rel_path.startswith(p.rstrip("/") + "/")
            for p in include_prefixes
        ):
            return False
    if any(rel_path.startswith(ex) for ex in exclude_prefixes):
        return False
    return True


def safe_remove(path):
    if os.path.islink(path) or os.path.isfile(path):
        os.unlink(path)
    elif os.path.isdir(path):
        shutil.rmtree(path, ignore_errors=True)


def extract_layer(repo, digest, dest, include_prefixes, exclude_prefixes, idx, total, size_bytes):
    token = get_token(repo)
    url = f"https://registry-1.docker.io/v2/{repo}/blobs/{digest}"
    req = urllib.request.Request(url, headers={"Authorization": f"Bearer {token}"})
    size_mb = size_bytes / (1024 * 1024)
    print(f"[Camada {idx}/{total}] Baixando e extraindo {digest[:19]} ({size_mb:.1f} MiB)...", flush=True)

    extracted = 0
    with urllib.request.urlopen(req, timeout=180) as resp:
        with tarfile.open(fileobj=resp, mode="r|*") as tf:
            for member in tf:
                rel = normalize_member(member.name)
                if not rel:
                    continue

                base = posixpath.basename(rel)
                parent = posixpath.dirname(rel)

                # Whiteout OCI: .wh..wh..opq limpa o diretorio pai
                if base == ".wh..wh..opq":
                    if matches_filters(parent, include_prefixes, exclude_prefixes):
                        target_dir = os.path.join(dest, parent)
                        if os.path.isdir(target_dir):
                            for entry in os.listdir(target_dir):
                                safe_remove(os.path.join(target_dir, entry))
                    continue

                # Whiteout OCI de arquivo especifico: .wh.<nome>
                if base.startswith(".wh."):
                    orig_rel = posixpath.join(parent, base[4:]) if parent else base[4:]
                    if matches_filters(orig_rel, include_prefixes, exclude_prefixes):
                        safe_remove(os.path.join(dest, orig_rel))
                    continue

                if not matches_filters(rel, include_prefixes, exclude_prefixes):
                    continue

                out_path = os.path.join(dest, rel)
                os.makedirs(os.path.dirname(out_path), exist_ok=True)

                if member.isdir():
                    os.makedirs(out_path, exist_ok=True)
                elif member.issym():
                    if os.path.lexists(out_path):
                        safe_remove(out_path)
                    os.symlink(member.linkname, out_path)
                    extracted += 1
                elif member.islnk():
                    link_rel = normalize_member(member.linkname)
                    link_target = os.path.join(dest, link_rel)
                    if os.path.lexists(out_path):
                        safe_remove(out_path)
                    if os.path.exists(link_target):
                        os.link(link_target, out_path)
                        extracted += 1
                elif member.isfile():
                    if os.path.lexists(out_path):
                        safe_remove(out_path)
                    src_f = tf.extractfile(member)
                    if src_f is not None:
                        with open(out_path, "wb") as dst_f:
                            shutil.copyfileobj(src_f, dst_f, length=1024 * 256)
                        try:
                            os.chmod(out_path, member.mode & 0o7777)
                        except OSError:
                            pass
                        extracted += 1

    print(f"  -> {extracted} arquivos/links extraidos desta camada.", flush=True)


def detect_sysroot(dest):
    candidates = []
    for root_dir, dirs, files in os.walk(dest):
        if "target-override" in root_dir:
            continue
        if "armle-v7" in dirs and os.path.isdir(os.path.join(root_dir, "armle-v7", "usr", "lib")):
            has_headers = os.path.isdir(os.path.join(root_dir, "usr", "include"))
            has_libc = (
                os.path.exists(os.path.join(root_dir, "armle-v7", "lib", "libc.so"))
                or os.path.exists(os.path.join(root_dir, "armle-v7", "lib", "libc.so.3"))
                or os.path.exists(os.path.join(root_dir, "armle-v7", "usr", "lib", "libc.so"))
            )
            score = (0 if has_headers else 1, 0 if has_libc else 1, 0 if root_dir.endswith("qnx6") else 1, len(root_dir))
            candidates.append((score, root_dir))
    if candidates:
        candidates.sort()
        return candidates[0][1]
    return ""


def main():
    ap = argparse.ArgumentParser(
        description="Extrai sysroot/toolchain QNX de imagem Docker/OCI sem daemon Docker."
    )
    ap.add_argument("--image", default="sw7ft/bb10-gcc9:latest", help="Imagem Docker/OCI de origem")
    ap.add_argument("--dest", default="/content/qnx-env", help="Diretorio de destino")
    ap.add_argument(
        "--prefix",
        action="append",
        dest="prefixes",
        help="Prefixo a incluir (pode repetir; padrao: root/bbndk, root/qnx, opt/, usr/local/)",
    )
    ap.add_argument("--all", action="store_true", help="Extrai todos os caminhos (ignora filtro de prefixos)")
    ap.add_argument("--start-layer", type=int, default=1, help="Indice 1-based da primeira camada a baixar/extrair")
    ap.add_argument("--dry-run", action="store_true", help="Apenas consulta o manifesto e lista camadas")
    args = ap.parse_args()

    repo, tag = parse_image(args.image)
    token = get_token(repo)
    manifest = fetch_manifest(repo, tag, token)
    layers = manifest.get("layers", [])
    total_mb = sum(l["size"] for l in layers) / (1024 * 1024)

    print(f"Imagem: {repo}:{tag} | Camadas: {len(layers)} | Total comprimido: {total_mb:.1f} MiB")
    if args.dry_run:
        for i, l in enumerate(layers, 1):
            print(f"  [{i:02d}/{len(layers)}] {l['digest'][:19]}  {l['size']/1024/1024:7.1f} MiB")
        return 0

    include_prefixes = () if args.all else tuple(args.prefixes or DEFAULT_PREFIXES)
    os.makedirs(args.dest, exist_ok=True)

    for i, layer in enumerate(layers, 1):
        if i < args.start_layer:
            continue
        extract_layer(
            repo=repo,
            digest=layer["digest"],
            dest=args.dest,
            include_prefixes=include_prefixes,
            exclude_prefixes=EXCLUDE_PREFIXES,
            idx=i,
            total=len(layers),
            size_bytes=layer["size"],
        )

    sysroot = detect_sysroot(args.dest)
    print("\n=== Extracao concluida ===")
    if sysroot:
        print(f"QNX_SYSROOT_DETECTED={sysroot}")
    else:
        print("AVISO: Nao foi possivel detectar automaticamente armle-v7/usr/lib; inspecione", args.dest)
    return 0


if __name__ == "__main__":
    sys.exit(main())
