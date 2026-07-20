#!/usr/bin/env bash
#
# Fetch a curated set of Khronos glTF sample models into assets/models/khronos/.
#
# Why a script instead of committing the files: these are third-party assets
# with their own licences (CC0 / CC-BY, see LICENSES.md in the upstream repo)
# and they total tens of megabytes. assets/models/ is git-ignored, so everyone
# fetches their own copy and the repo stays source-only — the same reasoning as
# pulling code dependencies with FetchContent rather than vendoring them.
#
# Why .glb: the binary container packs geometry AND textures into a single
# file, so each model is one download with no relative-path references to keep
# intact. (The multi-file .gltf layout is still supported by the loader — that
# is what a Sketchfab-style download looks like.)
#
# Pinned to an exact upstream commit for reproducibility, like every other
# dependency in this project.
#
# Usage:
#   tools/fetch_sample_models.sh            # fetch the curated set
#   tools/fetch_sample_models.sh --list     # show what would be fetched

set -euo pipefail

# Pinned upstream revision of KhronosGroup/glTF-Sample-Assets.
readonly UPSTREAM_SHA="2bac6f8c57bf471df0d2a1e8a8ec023c7801dddf"
readonly BASE_URL="https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/${UPSTREAM_SHA}/Models"

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/.." && pwd)"
dest_dir="${repo_root}/assets/models/khronos"

# Curated for range of coverage rather than volume:
#   Box              - the minimum viable glTF; untextured, 12 triangles
#   BoxTextured      - adds a base-colour texture and UVs
#   Duck             - classic textured model, geometry placed by a node transform
#   Avocado          - dense mesh with fine normals and large textures
#   Lantern          - MULTI-NODE: separate parts positioned by node transforms
#   CesiumMilkTruck  - MULTI-NODE: wheels placed relative to the body, so it
#                      lands as a heap at the origin if node transforms are
#                      ignored — the clearest regression test for that path
#   DamagedHelmet    - the standard PBR showcase; dense mesh + big textures, and
#                      the best stress test for the async load path
#
# (Suzanne is deliberately absent: upstream ships it only as multi-file glTF,
# with no .glb variant.)
readonly MODELS=(
    "Box"
    "BoxTextured"
    "Duck"
    "Avocado"
    "Lantern"
    "CesiumMilkTruck"
    "DamagedHelmet"
)

if [[ "${1:-}" == "--list" ]]; then
    printf 'Would fetch into %s:\n' "${dest_dir}"
    printf '  %s.glb\n' "${MODELS[@]}"
    exit 0
fi

mkdir -p "${dest_dir}"
printf 'Fetching %d models into %s\n' "${#MODELS[@]}" "${dest_dir}"
printf 'Upstream pinned at %s\n\n' "${UPSTREAM_SHA:0:12}"

failed=0
for model in "${MODELS[@]}"; do
    url="${BASE_URL}/${model}/glTF-Binary/${model}.glb"
    out="${dest_dir}/${model}.glb"

    if [[ -f "${out}" ]]; then
        printf '  %-16s already present, skipping\n' "${model}"
        continue
    fi

    # --fail so an HTTP error does not leave a file containing an error page.
    if curl -sSfL "${url}" -o "${out}"; then
        printf '  %-16s %s\n' "${model}" "$(du -h "${out}" | cut -f1)"
    else
        printf '  %-16s FAILED (%s)\n' "${model}" "${url}" >&2
        rm -f "${out}"
        failed=$((failed + 1))
    fi
done

# Record provenance next to the files, since the assets themselves are ignored.
cat > "${dest_dir}/SOURCE.txt" <<EOF
Khronos glTF Sample Assets
Source:  https://github.com/KhronosGroup/glTF-Sample-Assets
Commit:  ${UPSTREAM_SHA}
Fetched: $(date -u +"%Y-%m-%dT%H:%M:%SZ")

These files are third-party assets under their own licences (CC0 / CC-BY);
see LICENSES.md in the upstream repository for per-model terms. They are
git-ignored here — re-fetch with tools/fetch_sample_models.sh.
EOF

printf '\n'
if (( failed > 0 )); then
    printf '%d model(s) failed to download.\n' "${failed}" >&2
    exit 1
fi
printf 'Done. Run ./build/bin/m3b_gltf and pick one from the list.\n'
