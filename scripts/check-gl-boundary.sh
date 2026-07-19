#!/usr/bin/env bash
#
# GL quarantine check (Lumina invariant, see CLAUDE.md / docs/architecture.md).
#
# Only files under engine/rhi/backends/gl/ may include an OpenGL/glad header.
# This grep enforces that across the whole engine/ tree. It complements CMake
# target isolation (glad is linked ONLY to lumina_rhi_gl, so a stray include
# won't link) — the grep additionally catches a leak in a header that happens
# to still compile, and gives a precise, fast, CI-friendly failure.
#
# Exit 0 = clean, 1 = a violation was found (prints the offending lines).

set -euo pipefail

# Resolve repo root from this script's location, so it runs from anywhere.
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd "${script_dir}/.." && pwd)"

engine_dir="${repo_root}/engine"
allowed_prefix="engine/rhi/backends/gl/"

# Match includes of glad or desktop-GL headers:
#   #include <glad/gl.h>, "glad/gl.h", <GL/gl.h>, <GL/glext.h>, <OpenGL/...>
pattern='#[[:space:]]*include[[:space:]]*[<"](glad/|GL/|OpenGL/)'

# Gather candidate hits (grep exits 1 when there are none; tolerate that).
hits="$(grep -rnE --include='*.hpp' --include='*.h' --include='*.cpp' \
    "${pattern}" "${engine_dir}" || true)"

violations=""
while IFS= read -r line; do
    [ -z "${line}" ] && continue
    # Path relative to repo root for a clean allowed-prefix comparison.
    rel="${line#${repo_root}/}"
    case "${rel}" in
        ${allowed_prefix}*) : ;;                       # allowed location
        *) violations+="${rel}"$'\n' ;;
    esac
done <<< "${hits}"

if [ -n "${violations}" ]; then
    echo "GL boundary violation: OpenGL/glad headers included outside ${allowed_prefix}" >&2
    echo "${violations}" >&2
    exit 1
fi

echo "GL boundary check passed: no GL headers outside ${allowed_prefix}"
